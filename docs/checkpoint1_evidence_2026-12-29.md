# Checkpoint 1 evidence summary (2026-12-29)

Checkpoint 1 wording (docs/todo.md section 8):
"Keyframes complete: chroma + color, all sizes, lossless+lossy,
multi-frame streams, CLI app produces valid .ivf/.obu from y4m".

Status: **PARTIAL**.
The keyframe and 8-bit low-delay P surfaces are broad.
2026-12-30 update: 10-bit low-delay P is supported on 64x64 tile grids up to 128 tiles (multi-tile); P mode/MV decision uses 8-bit downshifted planes.
2026-12-30 update: restoration is supported on explicit multi-tile keyframes and all-intra multi-frame grids (not only single-tile keyframes); see the CDEF-4d R4b-3 evidence below.
2026-12-30 update: restoration is also supported for monochrome input (single-frame, all-intra multi-frame, low-delay P, single-tile and multi-tile); see the CDEF-4d R4b-4 evidence below.
2026-12-30 update: deblock and CDEF are supported on explicit multi-tile keyframes and all-intra multi-frame keyframes, including the chained deblock -> CDEF -> restoration path; low-delay P deblock/CDEF remains refused.
2026-12-30 update: loop restoration is also supported for 10-bit keyframes (single-frame and all-intra multi-frame, single-tile and multi-tile, 4:2:0 and monochrome) and for 10-bit low-delay P (CDEF-4d R4b-6); the 10-bit search uses 8-bit downshifted planes and highbd restoration filtering applies the selected coefficients.
2026-12-30 update: deblock and CDEF are also supported for monochrome keyframes (single-frame and all-intra multi-frame, single-tile and multi-tile, including the full deblock -> CDEF -> restoration chain, CDEF-4d R4b-7); low-delay P deblock/CDEF remains refused.
2026-12-30 update: deblock and CDEF are also supported for 8-bit low-delay P (4:2:0 and monochrome, single-tile and multi-tile 64x64 grids, including the full deblock -> CDEF -> restoration chain, CDEF-4d R4b-8); 10-bit deblock/CDEF remains refused.
2026-12-30 update: deblock and CDEF are also supported for 10-bit keyframes (4:2:0 and monochrome, single-tile and multi-tile, all-intra multi-frame, including the full deblock -> CDEF -> restoration chain, CDEF-4d R4b-9); 10-bit low-delay deblock/CDEF remains refused.
2026-12-30 update: deblock and CDEF are also supported for 10-bit low-delay P (4:2:0 and monochrome, single-tile 64x64 and multi-tile 64x64 grids, including the two-pass deblock -> CDEF -> restoration chain, CDEF-4d R4b-10); lossless deblock/CDEF/restoration remain refused.
2026-12-30 update: lossless frames now accept the deblock, CDEF and restoration flags and bypass the filters, matching the reference's coded_lossless/all_lossless gates (CDEF-4d R4b-11); the emitted lossless recon equals the source and the stream decodes with FFmpeg/libdav1d and libaom-av1.
2026-12-30 update: 8-bit 4:4:4 lossless single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) are supported (Checkpoint 1 4:4:4 slice 1); the 4:4:4 C444 y4m stream, HIGH-profile SPS, lossless 4:4:4 chroma walk and recon return are wired, and decoders match the source. 4:4:4 lossy, 10-bit 4:4:4, 4:4:4 multi-tile/low-delay P and 4:2:2 remain open.
2026-12-30 update: 8-bit 4:4:4 lossy single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) are also supported (Checkpoint 1 4:4:4 slice 2); each 64x64 chroma block is coded as four TX_32X32 DCT_DCT TUs with per-TU DC prediction (AV1 caps chroma transforms at 32x32), and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. 4:4:4 in-loop filters, low-delay P, multi-tile, 10-bit 4:4:4 and 4:2:2 remain open.
2026-12-30 update: 8-bit 4:4:4 multi-tile keyframes (explicit tile logs, 2x1/2x2, single-frame and all-intra multi-frame) are supported for lossless and lossy (Checkpoint 1 4:4:4 slice 3); the multi-tile keyframe walk now carries chroma444 and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. 4:4:4 in-loop filters, low-delay P, 10-bit 4:4:4 and 4:2:2 remain open.
2026-12-30 update: 10-bit 4:4:4 lossless single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) are supported (Checkpoint 1 4:4:4 slice 4) via C444p10 y4m input, HIGH-profile 10-bit SPS and full-size 4x4 WHT chroma TUs; FFmpeg/libdav1d and libaom-av1 decode to the exact 4:4:4 10-bit source. 10-bit 4:4:4 lossy/multi-tile, 4:4:4 in-loop filters/low-delay P and all 4:2:2 remain open.
2026-12-30 update: 10-bit 4:4:4 lossy single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) are supported (Checkpoint 1 4:4:4 slice 5); each 64x64 chroma block is coded as four TX_32X32 DCT_DCT TUs per plane with per-TU DC prediction from the current reconstruction, and FFmpeg/libdav1d and libaom-av1 decode raw yuv444p10le to encoder recon. 10-bit 4:4:4 multi-tile, 4:4:4 in-loop filters/low-delay P and all 4:2:2 remain open.
2026-12-30 update: 10-bit 4:4:4 multi-tile keyframes (explicit tile logs, 2x1/2x2, single-frame and all-intra multi-frame) are supported for lossless and lossy (Checkpoint 1 4:4:4 slice 6); `encodeKeyframeTilesGrid10` now copies full-size chroma tiles and passes the chroma444 flag per tile, and FFmpeg/libdav1d and libaom-av1 decode raw yuv444p10le to encoder recon. 4:4:4 in-loop filters/low-delay P and all 4:2:2 remain open.
2026-12-30 update: deblocking is wired for lossy 8-bit and 10-bit 4:4:4 keyframes (single/multi-tile, single-frame and all-intra multi-frame) (Checkpoint 1 4:4:4 slice 7); the deblock driver takes the chroma subsampling from `DeblockContext` and the l20 glue uses full-size chroma scratch for 4:4:4, and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. 4:4:4 CDEF/restoration, 4:4:4 low-delay P and all 4:2:2 remain open.
2026-12-30 update: CDEF is wired for lossy 8-bit and 10-bit 4:4:4 keyframes (single/multi-tile, single-frame and all-intra multi-frame), including the deblock+CDEF chain (Checkpoint 1 4:4:4 slice 8); the CDEF driver takes chroma subsampling from `CdefFrameCtx`, the 8-bit filter dispatch keeps chroma strength/damping semantics for the 8x8 4:4:4 chroma blocks, and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. 4:4:4 restoration, 4:4:4 low-delay P and all 4:2:2 remain open.
2026-12-30 update: restoration is wired for lossy 8-bit and 10-bit 4:4:4 keyframes (single/multi-tile, single-frame and all-intra multi-frame), alone and in the full deblock -> CDEF -> restoration chain (Checkpoint 1 4:4:4 slice 9); the restoration drive uses full-size chroma planes with cm subsampling 0/0 and the frame-header restoration mode writes the chroma unit-size bit only when min(subsampling_x, subsampling_y) != 0 (AV1 spec 5.9.20 / libaom read_restoration_mode); FFmpeg/libdav1d and libaom-av1 decode to encoder recon. 4:4:4 low-delay P and all 4:2:2 remain open.
2026-12-30 update: 8-bit 4:4:4 lossless and lossy single-tile keyframes are supported on the generic keyframe-grid geometry (partial-edge 16x16 leaves and clipped 64x64 leaves; e.g. 176x144, 40x48 and 16x16) (Checkpoint 1 4:4:4 slice 10); the 8-bit leaf16 gained 4:4:4 lossless 4x4 WHT chroma TUs and a 16x16 lossy chroma block coded as one TX_16X16 DCT_DCT TU per plane, and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. 10-bit 4:4:4 partial-edge still requires 64-multiple dims; 4:4:4 low-delay P and all 4:2:2 remain open.
2026-12-30 update: 10-bit 4:4:4 lossless and lossy single-tile keyframes are supported on the generic keyframe-grid geometry (partial-edge 16x16 leaves and clipped 64x64 leaves; e.g. 176x144, 40x48 and 16x16) (Checkpoint 1 4:4:4 slice 11); the HBD leaf16 gained 4:4:4 lossless 4x4 WHT chroma TUs and a 16x16 lossy chroma block coded as one TX_16X16 HBD DCT_DCT TU per plane, and FFmpeg/libdav1d and libaom-av1 decode raw yuv444p10le to encoder recon. 4:4:4 low-delay P and all 4:2:2 remain open.
2026-12-30 update: deblocking is also wired for lossy 8-bit and 10-bit 4:4:4 keyframes on the generic partial-edge keyframe grid (176x144, 40x48; 16x16 has no deblockable edge) (Checkpoint 1 4:4:4 slice 12); the explicit partial-edge 4:4:4 deblock refusal was removed and FFmpeg/libdav1d and libaom-av1 decode to encoder recon. CDEF and restoration remain restricted to 64-multiple dimensions; 4:4:4 low-delay P and all 4:2:2 remain open.
2026-12-30 update: 8-bit 4:2:2 lossless single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) are supported (Checkpoint 1 4:2:2 slice 1) via C422 y4m input, PROFESSIONAL profile (2) with subsampling 1/0 and BLOCK_32X64 lossless chroma blocks; FFmpeg/libdav1d and libaom-av1 decode raw yuv422p to the exact source/recon. 10-bit, lossy, multi-tile and low-delay P 4:2:2 remain open, as do 4:4:4 low-delay P and the full HBD decision.
2026-12-30 update: 10-bit 4:2:2 lossless single-tile keyframes at width/height multiples of 64 (single-frame and all-intra multi-frame) are supported (Checkpoint 1 4:2:2 slice 2) via C422p10 y4m input, PROFESSIONAL profile (2) 10-bit with subsampling 1/0 and BLOCK_32X64 lossless chroma blocks; FFmpeg/libdav1d and libaom-av1 decode raw yuv422p10le to the exact source/recon. Lossy, multi-tile and low-delay P 4:2:2 remain open, as do 4:4:4 low-delay P and the full HBD decision.
2026-12-30 update: 8-bit and 10-bit 4:2:2 lossless multi-tile keyframes (explicit tile logs, 2x1/2x2, single-frame and all-intra multi-frame) are supported (Checkpoint 1 4:2:2 slice 3); the multi-tile keyframe walk carries chroma422 with full-height chroma tiles and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le to the exact source/recon. Lossy and low-delay P 4:2:2 remain open, as do 4:4:4 low-delay P and the full HBD decision.
2026-12-30 update: 8-bit and 10-bit 4:2:2 lossless single-tile keyframes now cover the generic partial-edge keyframe grid (176x144, 96x64, 64x80, 40x48) via the generalized leaf16 lossless chroma walk (8x16 chroma, BLOCK_8X16); FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le to the exact source/recon. Lossy/low-delay P 4:2:2, partial-edge multi-tile 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: 8-bit 4:2:2 lossy keyframes are supported at 64-multiple dimensions (single-tile, multi-tile and all-intra multi-frame); a 64x64 luma leaf maps to a 32x64 chroma block coded as two TX_32X32 DCT_DCT TUs (AV1 4:2:2 chroma tx for a 64x64 luma block is TX_32X32, not TX_32X64). FFmpeg/libdav1d and libaom-av1 decode to the exact encoder recon. 10-bit lossy and partial-edge lossy 4:2:2, 4:2:2 in-loop filters, low-delay P 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: 10-bit 4:2:2 lossy keyframes are supported at 64-multiple dimensions (single-tile, multi-tile and all-intra multi-frame) via two TX_32X32 DCT_DCT chroma TUs per 32x64 chroma block; FFmpeg/libdav1d and libaom-av1 decode raw yuv422p10le to the exact encoder recon. Lossy partial-edge 4:2:2, 4:2:2 in-loop filters, low-delay P 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: deblocking is wired for lossy 8-bit and 10-bit 4:2:2 keyframes (single-tile and multi-tile, 64-multiple dims); the deblock glue now takes a trailing chroma422 flag and sets chromaSubsamplingY=0 with full-height chroma planes. FFmpeg/libdav1d and libaom-av1 decode to the exact deblocked encoder recon. 4:2:2 CDEF/restoration, lossy partial-edge 4:2:2, low-delay P 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: CDEF is wired for lossy 8-bit and 10-bit 4:2:2 keyframes (single-tile and multi-tile, 64-multiple dims); the CDEF glue now takes a trailing chroma422 flag, filters full-height half-width chroma planes and drives the CDEF driver with chroma subsampling 1/0. FFmpeg/libdav1d and libaom-av1 decode to the exact CDEF-filtered encoder recon. 4:2:2 restoration, lossy partial-edge 4:2:2, low-delay P 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: restoration is wired for lossy 8-bit and 10-bit 4:2:2 keyframes (single-tile and multi-tile, 64-multiple dims), including the combined deblock -> CDEF -> restoration chain; the restoration drive takes a trailing chroma422 flag, uses half-width/full-height chroma planes (subsamplingX=1, subsamplingY=0) and passes the flag through the 8-bit-downshifted HBD search. FFmpeg/libdav1d and libaom-av1 decode to the exact restored encoder recon. Lossy partial-edge 4:2:2, low-delay P 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: CDEF is wired on the generic partial-edge keyframe grid for 8-bit and 10-bit 4:2:0 and 4:4:4 keyframes; the CDEF glue builds the forced keyframe-tree mi-grid (64x64 roots plus 16x16 partial-edge leaves) and uses ceil filter-block counts, and the CDEF driver clamps its filter blocks at the frame edge. FFmpeg/libdav1d and libaom-av1 decode to the exact CDEF-filtered encoder recon on 176x144, 40x48 and 128x96. Restoration remains 64-multiple only on partial-edge geometries.
2026-12-30 update: 8-bit and 10-bit lossy 4:2:2 keyframes now cover the generic partial-edge keyframe grid. A 16x16 luma partial-edge leaf maps to an 8x16 chroma block coded as one TX_8X16 DCT_DCT TU per plane; the transforms library gained defaultScan8x16 and quantizeFp8x16 (128 coefficients, log_scale 0) for that path. Deblock and CDEF are wired for partial-edge lossy 4:2:2; restoration remains 64-multiple only there. FFmpeg/libdav1d and libaom-av1 decode to the exact encoder recon. Low-delay P 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: restoration is wired on the generic partial-edge keyframe grid for 8-bit and 10-bit 4:2:0, 4:4:4 and 4:2:2 keyframes. The restoration drive now accepts non-64 frame dimensions with ceil unit counts and runs the search as one segment covering every unit of each plane; the single-segment change also fixed an ASan heap-buffer-overflow in searchNorestoreSeg that the first 4:2:0 128x96 --deblock --cdef --restoration probe hit. The full deblock -> CDEF -> restoration chain is wired on partial-edge geometries for all three chroma formats. FFmpeg/libdav1d and libaom-av1 decode to the exact filtered encoder recon. Low-delay P 4:2:2, 4:4:4 low-delay P and the full HBD decision remain open.
2026-12-30 update: multi-tile keyframes now cover the generic partial-edge keyframe grid for 8-bit and 10-bit 4:2:0, 4:4:4 and 4:2:2. keyframeUniformTiles accepts multiples of 8 with ceil SB counts and clamps the last tile column/row at the frame edge; the 8-bit tile walk loop bounds use ceil SB ends; the 10-bit tile walk accepts partial tile dimensions and its top-level 64-multiple guard is removed; the 4:4:4 partial-edge multi-tile guard is removed. The full deblock -> CDEF -> restoration chain is wired on partial-edge multi-tile lossy keyframes. FFmpeg/libdav1d and libaom-av1 decode to the exact encoder recon. 4:4:4 low-delay P, 4:2:2 low-delay P and the full HBD decision remain open.
2026-12-30 update: lossless keyframes now cover every width/height multiple of 8 up to 4096. An incomplete 16x16 node splits into 8x8 leaves (width/height residues 8 or 24 mod 64, and small grids such as 24x24); 8x8 lossless leaves are wired for 8-bit and 10-bit 4:2:0, 4:4:4 and 4:2:2, single-tile and multi-tile, with lossless CFL allowed only for a 4x4 chroma block (the 4:2:0 8x8 luma leaf). Lossy keyframes still require complete 16x16 leaves and refuse geometries needing 8x8 leaves. FFmpeg/libdav1d and libaom-av1 decode every probed lossless stream to the exact encoder recon/source.
2026-12-30 update: lossy keyframes now also cover the 8x8 partial-edge leaves. 8x8 luma is TX_8X8 DCT_DCT; 8x8 chroma is TX_4X4 (4:2:0), TX_8X8 (4:4:4) or TX_4X8 (4:2:2). Transforms gain defaultScan4x8 and quantizeFp4x8; HBD 4:2:0 4x4 chroma uses the N2 4x4 core with the live bit depth. keyframeTreeMiBsize/keyframeTreeWalk emit BLOCK_8X8 for the 8x8 leaves, so deblock, CDEF and restoration run on the full chain. FFmpeg/libdav1d and libaom-av1 decode every probed lossy stream to the exact encoder recon. 4:4:4 low-delay P, 4:2:2 low-delay P and the full HBD decision remain open.
2026-12-30 update: 8-bit lossless low-delay P is now wired for 4:4:4 (C444) and 4:2:2 (C422). P frames use zero-MV single-reference LAST prediction (luma 64x64; chroma 64x64 for 4:4:4 or 32x64 for 4:2:2) with forced inter leaf symbols and ONLY_4X4 WHT residual TUs; keyframes at GOP boundaries use the lossless keyframe tree walk per 64x64 tile; carried CDFs and 64x64 multi-tile grids are supported. FFmpeg/libdav1d and libaom-av1 decode to the exact source. Lossy and 10-bit 4:4:4/4:2:2 low-delay P remain open, as do the full HBD decision.
2026-12-30 update: 8-bit low-delay P for 4:4:4 and 4:2:2 now covers lossy as well as lossless. P frames use zero-MV single-reference LAST prediction; lossless codes ONLY_4X4 WHT residual TUs, lossy codes TX_64X64 DCT_DCT luma and TX_32X32 DCT_DCT chroma TUs (four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane) with the forced/inter leaf plan and the full deblock -> CDEF -> restoration chain. Keyframes at GOP boundaries use the generic keyframe tree walk per tile; carried CDFs and 64x64 multi-tile grids work. FFmpeg/libdav1d and libaom-av1 decode to the exact encoder recon. 10-bit 4:4:4/4:2:2 low-delay P and the full HBD decision remain open.
2026-12-30 update: 10-bit (HBD) low-delay P is now wired for 4:4:4 and 4:2:2 with the same zero-MV LAST leaf. New encodeFrameInterZeroMvChromaHbd10Q codes HBD lossless 4x4 WHT residual TUs or HBD lossy TX_64X64 luma (compacted token domain, quantizeFpHb log_scale 2) and TX_32X32 chroma TUs (four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane), with the TX_MODE_SELECT tx-size symbol and optional restoration block. lowDelayPEncodeFrame10 gained chroma-format-aware tile/plane geometry, keyframe-restoration and P pass-2 paths, deblock/CDEF/restoration chroma flags, and StreamConfig HIGH/PROFESSIONAL profile fields. Fixed during the slice: copyReconToPrev16 still used W/2,H/2 strides and dimensions for prevU16/prevV16, so 10-bit 4:4:4/4:2:2 P frames encoded chroma residuals against a misplaced reference; generalizing it made FFmpeg/libdav1d and libaom-av1 decode exact recon for all 14 probe cases. The full HBD low-delay P decision for 4:2:0/mono remains open.
2026-12-30 update: 12-bit keyframes are now wired for 4:4:4 (C444p12) and 4:2:2 (C422p12), lossless and lossy, single-tile and multi-tile, on the generic keyframe grid (including partial-edge 16x16/8x8 leaves). The HBD keyframe walk and lossless TU emitter take a bit-depth parameter (bd=12), y4m parsing accepts 444p12/422p12, and the stream writer admits PROFESSIONAL profile 12-bit 4:4:4/4:2:2 (high_bitdepth=1, twelve_bit=1, subsampling 0/0 or 1/0). 12-bit deblock is now wired as well: applyDeblockToRecon10 and keyframeDeblock10 thread the live bit depth into the deblock filter-level derivation (acQuantQtx(qindex, 0, bitDepth)), the pick bit depth and the HBD deblock kernels (bd=12); lossy 12-bit 4:4:4/4:2:2 keyframes accept --deblock on the 64-multiple and generic partial-edge grids. 12-bit CDEF is now wired too: applyCdefToRecon10 threads the live bit depth into PickQpParams.bitDepth and ctx.encoderBitDepth so the CDEF driver derives coeffShift = bitDepth - 8 (4 at 12-bit) and reads the 12-bit CDEF quant table; lossy 12-bit 4:4:4/4:2:2 keyframes accept --cdef and --deblock --cdef on the 64-multiple and generic partial-edge grids. 12-bit restoration is now wired too: restorationDriveFrameHighbd takes a trailing bitDepth (default 10) used for the 8-bit search downshift (>> (bitDepth - 8): 2 at 10-bit, 4 at 12-bit), cm.bitDepth and saverCm.bitDepth; the highbd restoration/search path (clipPixelHighbd, computeStatsHighbd 12-bit divider, wiener/sgr highbd apply) already had 12-bit arms. Lossy 12-bit 4:4:4/4:2:2 keyframes accept --restoration and the full --deblock --cdef --restoration chain on the 64-multiple and generic partial-edge grids. 12-bit low-delay P for 4:4:4/4:2:2 is now wired as well: encodeFrameInterZeroMvChromaHbd10Q takes a trailing bitDepth (default 10) used for the lossless inter WHT inverse, quant tables, highbd transforms and recon (emitHbdLosslessInter4x4TU takes bd); LowDelayPEncoder carries bitDepth and lowDelayPEncodeFrame10 threads it through the keyframe walk, the zero-MV P leaf, deblock, CDEF, restoration and the pass-2 calls; the 10-bit StreamConfig block now sets encoderBitDepth = enc->bitDepth and PROFESSIONAL profile for 12-bit 4:4:4 (the external probe caught a 10-bit/HIGH SPS that made both decoders produce a 10-bit interpretation). 12-bit 4:2:0 keyframes are now wired as well (C420p12 input, PROFESSIONAL profile for every 12-bit format): lossless and lossy, single-frame and all-intra multi-frame, single/multi-tile on the generic grid with deblock/CDEF/restoration; 12-bit 4:2:0 low-delay P is now wired as well: encodeHbd10InterLeaf and encodeFrameInterHbd10Q take a trailing bitDepth (default 10) used for the inter prediction carrier bit depth, the quant tables, the HBD forward/inverse transforms and the lossless WHT; the 4:2:0 branch of lowDelayPEncodeFrame10 shifts 16-bit planes to 8-bit decision planes by >> (bitDepth - 8) and passes enc->bitDepth to the HBD inter leaf; the low-delay P driver StreamConfig selects PROFESSIONAL profile for 12-bit 4:2:0 (with profile 0 frame assembly failed with rc=-4). 12-bit 4:2:0 P keeps the named 8-bit-downshifted P decision. 12-bit monochrome is now wired as well: Cmono12 input, PROFESSIONAL profile, keyframes and low-delay P through the HBD 4:2:0/mono walker and leaf with monochrome plane count and the deblock/CDEF/restoration chain. The create bit-depth check is tightened to exactly 8, 10 or 12 (hbd10 = bit_depth >= 10 had admitted 11/13-bit, caught by the stale ABI bad-config test). FFmpeg/libdav1d and libaom-av1 decode every probed 12-bit stream (unfiltered, deblocked, CDEF, restoration, full chain, 4:2:0 keyframes and low-delay P, monochrome keyframes and low-delay P) to the exact encoder recon. The full HBD low-delay P decision for 4:2:0/mono remains open.
2026-12-30 update: the 10-bit and 12-bit restoration search now runs on the real bit-depth planes. The pinned reference's normal build has CONFIG_ENABLE_HIGH_BIT_DEPTH=1, so the port now wires the highbd branches the earlier slices had left unwired: getPixelProjError dispatches to highbdPixelProjError, searchWienerSeg computes highbd Wiener statistics (computeStatsHighbd with the live bit-depth divider), searchSgrprojSeg offsets uint16 planes in element units, the drive threads a highbd SSE walker (driveSsePartHighbd) and the highbd convolve wall into trial filtering, and restorationDriveFrameHighbd runs a full highbd search (restorationSearchFrameHbd) instead of downshifting to an 8-bit drive. The named 8-bit-downshifted restoration-search limitation is removed for 10/12-bit; the 8-bit drive is unchanged.
2026-12-31 update: low-delay P on 4:2:0/mono (10-bit and 12-bit) now re-ranks the injected inter candidates on the real high-bit-depth planes: chooseInterHbdCandidate re-predicts each simple single-reference candidate through the HBD prediction wall on real uint16 source/reference planes, measures luma+chroma HBD SSE and selects with RDCOST(full_lambda_md[1], 8-bit full-RD total rate, hbdSse); the winner drives the HBD inter leaf. The full-RD stage and the ME/injection front-end remain 8-bit (named deviation; the full HBD full-RD decision remains open). FFmpeg/libdav1d and libaom-av1 decode every probed 10/12-bit 4:2:0/mono P stream to the exact encoder recon; old-vs-new streams differ on 10-bit checker and all 12-bit cases.
2026-12-31 update (slice 2): for lossy low-delay P (qindex > 0) on 4:2:0/mono, chooseInterHbdCandidate now scores each candidate on the real high-bit-depth fixed-emission chain: HBD forward transform (TX_64X64 luma in the 32x32 token domain, TX_32X32 chroma), quantizeFpHb with buildQuantTablesBd(qindex, bitDepth), inverse transform on the prediction (reconstruction SSE over luma and chroma), and the txbEstimateCoeffBits coefficient-bit estimate over the default inter rate tables (rate = fastLumaRate + luma/chroma coefficient bits), with cost RDCOST(full_lambda_md[1], rate, reconSse). Lossless qindex == 0 keeps the slice-1 prediction-SSE scoring and the 8-bit full-RD total rate. The candidate set and its trace still come from the 8-bit ME/injection/full-RD front-end, and the HBD scoring uses the fixed emission TX (no TX-mode search; named deviation). All probed 10/12-bit 4:2:0/mono lossy P streams decode to the exact encoder recon; slice-1-vs-slice-2 streams differ on 10-bit 128x128 checker full-chain and all five probed 12-bit cases.
2026-12-31 update (steering item 3, slice 1): the zero-MV LAST leaf for 4:4:4/4:2:2 low-delay P is replaced by a searched P leaf for 8-bit and HBD (10/12-bit). The l19 inter prediction adapter now predicts chroma at the format's real subsampling (4:4:4 0/0, 4:2:2 1/0, 4:2:0 1/1 unchanged), and both 4:4:4/4:2:2 emitters (encodeFrameInterZeroMvChromaQ / encodeFrameInterZeroMvChromaHbd10Q) take an optional searched ClBlk + prediction callback: they predict at the searched mode/MV on the real 4:4:4/4:2:2 planes and emit the searched inter leaf symbols (mode, MV, predmv, DRL) with the residual chain unchanged. The low-delay P driver runs the real 64x64 inter decision (decideInterBlock64) for 8-bit on the real luma tile plus a 4:2:0 chroma proxy downsampled from the real 4:4:4/4:2:2 chroma, and for HBD on an 8-bit downshifted luma + proxy decision, then emits the searched leaf with real-format prediction/residual; restoration pass-2 uses the stored searched decisions. NAMED DEVIATION: the decision's chroma geometry (and HBD's decision bit depth) remains a 4:2:0/8-bit proxy; prediction and residual coding use the real formats at the searched MV.
2026-12-31 update (steering item 3, slice 2): the 10/12-bit 4:4:4/4:2:2 low-delay P decision now runs the real-plane HBD re-rank instead of keeping only the 8-bit-downshifted proxy decision. InterHbdRerankInput gains chroma444/chroma422; HBD prediction uses the real subsampling (4:4:4 0/0, 4:2:2 1/0, 4:2:0 1/1); prediction SSE covers every real chroma sample; lossy scoring transforms/quantizes/inverse-reconstructs and coefficient-rate-estimates each TX_32X32 chroma TU (four for 4:4:4, two for 4:2:2, one for 4:2:0); and the 10/12-bit 4:4:4/4:2:2 driver branch calls chooseInterHbdCandidate on the real uint16 planes after the proxy decision, replacing the emitted ClBlk's mode/MV/ref/predmv/DRL with the winner. NAMED DEVIATION: the candidate set still comes from the 8-bit downshifted 4:2:0-proxy decision, and 8-bit 4:4:4/4:2:2 still uses the proxy decision without a real-plane re-rank.
2026-12-31 update (steering item 3, slice 3): 8-bit 4:4:4/4:2:2 low-delay P now runs the real-plane 8-bit re-rank after the 4:2:0-proxy decision. InterRerankInput / InterRerankResult and chooseInterCandidate re-evaluate every simple single-reference trace candidate on the real 8-bit planes: prediction through the l19 adapter at the real subsampling (4:4:4 0/0, 4:2:2 1/0, 4:2:0 1/1); lossless qindex == 0 scores the real-plane prediction SSE with the trace candidate's totalRate; lossy qindex > 0 scores the fixed-emission 8-bit chain (TX_64X64 luma DCT_DCT compacted to the 32x32 token domain via quantizeFp64x64Token, TX_32X32 chroma DCT_DCT TUs: four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane, via quantizeFp32x32; inverse transform on the prediction for the reconstruction SSE; txbEstimateCoeffBits coefficient bits; rate = fastLumaRate + coeff bits) with cost RDCOST(full_lambda_md[0], rate, dist). The 8-bit driver branch calls chooseInterCandidate on the real luma/chroma planes after decideInterBlock64 and replaces the emitted ClBlk's mode/MV/ref/predmv/DRL with the winner (tileDecisions updated so restoration pass-2 uses it). NAMED DEVIATION: the candidate set still comes from the 4:2:0-proxy decision, and the lossless re-rank keeps the trace's totalRate (proxy chroma rate).
2026-12-31 update (steering item 4, proof-matrix part 3): the bounded decoder-verified matrix is re-baselined on the searched low-delay P code and extended by 1,128 new cases: low-delay P over all 12 format/depth combinations at 20 64-multiple shapes up to 384x384 (lossless + q100, 4 frames gop 4, full chain, 480 cases), mid/high qp (`--qp 50` and `--qp 180`, 4 shapes, 96 cases each: 48 lossy at that qp plus 48 repeated lossless), 8-frame gop 4 (96) and gop 3 (48), 4-frame gop 8 (48), multi-tile `--tiles 2x2`/`3x2`/`4x4` (24 each), and checker / noise content patterns (96 each). All passed with 0 failures (decoded raw == encoder recon from FFmpeg/libdav1d and libaom-av1, lossless recon == source, lossy recon != source, matching byte length); cumulative bounded matrix 13,680 + 1,128 = 14,808 cases. `tools/probe_size_matrix.py` gains `--pattern ramp|checker|noise` (default `ramp` is byte-identical to the pattern earlier runs used; no encoder or CLI code changed in this slice).
2026-12-31 update (steering item 3, slice 4): lossless qindex == 0 on 4:4:4/4:2:2 low-delay P no longer scores prediction SSE with the trace candidate's totalRate. Lossless recon is exact (candidate distortion 0), so chooseInterCandidate / chooseInterHbdCandidate now estimate the real-plane 4x4 WHT coefficient bits of every TU: the same levels the lossless inter TU emitter codes (fwht4x4, reference transpose, /4) on the real luma and chroma planes (4:4:4 64x64, 4:2:2 32x64; HBD 10/12-bit residual), estimated with txbEstimateCoeffBits over buildDefaultInterRateTables(qindex 0, allowHighPrecisionMv 1) at TX_4X4. Rate = fastLumaRate + WHT coefficient bits; cost = RDCOST(fullLambda, rate, 0). The trace candidate's totalRate is no longer read by the re-rank. NAMED DEVIATION remaining for item 3: the candidate set still comes from the 4:2:0-proxy decision.
2026-12-31 update (steering item 4, proof-matrix part 4 + 8-bit low-delay P CDEF fidelity fix): the bounded decoder-verified matrix gains 1,392 low-delay P cases (details below): exhaustive 64-multiple shapes 64..384 (36 shapes) x all 12 formats x lossless/q100 4 frames gop 4 full chain (864), single-filter P matrices for deblock, CDEF and restoration on 4 shapes x all 12 formats (96 each), `--qp 20` and `--qp 220` full chain (96 each), and 16-frame gop 4 full chain on 2 shapes x 12 formats (48); 1,392 cases, 0 failures after the fix below, cumulative bounded matrix 14,808 + 1,392 = 16,200 cases. The `--qp 220` run exposed a real 8-bit low-delay P CDEF encoder bug: on a fully skipped 64x64 tile the encoder applied CDEF while the decoder excludes skipped blocks from its CDEF list (the frame header carries the skip bits). applyCdefToRecon8 now takes a per-64x64 `blockSkip` grid built from the driver's emitted tile decisions and marks those 16x16 mi cells skip, so computeCdefList drops the same units as the decoder; P frames also now take the reference inter strength formulas (svt_pick_cdef_from_qp, enc_cdef.c:835) instead of the keyframe branch: applyCdefToRecon8/applyCdefToRecon10 take a trailing isKeyFrame (default true for the keyframe callers) and the low-delay P driver passes its frame-type flag. Pre-fix: 5 of 96 `--qp 220` cases failed decoder equality (420_8 192x128, 420_8 256x256, mono_8 128x128, mono_8 192x128, mono_8 256x256); the CDEF-only mismatch was 21,551 bytes on 420_8 192x128 and 31,705 on mono_8 128x128, absent for keyframes and 10-bit, and first appeared at mono qp193 (2,912 bytes). Re-running the part-3 matrices (936 cases inside the existing baseline) on the fixed code also gave 0 failures. Full Release CTest 25/25 in 280.17 s; full Debug ASan CTest 25/25 in 1091.18 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 1, slice 1): the HBD low-delay P 4:2:0/mono re-rank now also decides `skip` on the real high-bit-depth planes instead of discarding the proxy state. `InterHbdRerankInput` gains `int skipSearch`; for lossy qindex > 0 each candidate compares the coded-residual HBD RDCOST (`RDCOST(fullLambdaHbd, fastLumaRate + coeffBits, reconSse)`) with the skip RDCOST (`RDCOST(fullLambdaHbd, fastLumaRate, predSse)`, reconstruction = prediction, no coefficient bits); skip wins on a tie (fewer residual symbols) and `InterHbdRerankResult` gains `candHbdSkip`. The driver's HBD 4:2:0/mono branch normalizes the proxy skip/tx_depth to 0, sets `skipSearch`, and copies the winning candidate's skip flag to `ClBlk`, `tileDecisions` and `F1FrameDecision`; `encodeHbd10InterLeaf` now honors `searchedDecision->block_mi.skip` (writes the skip flag and TX_MODE_SELECT tx-size with the skip context, and skips the luma/chroma TX/quant/coefficient/recon blocks when skip=1; lossless and 4:4:4/4:2:2 keep skip=0), and the 10-bit deblock mi-grid and new 10-bit `applyCdefToRecon10` blockSkip grid follow the signalled skip. RED: `applyCdefToRecon10` C2660 (15 arguments) and `candHbdSkip`/`skipSearch` C2039. GREEN: l6 CDEF 7 cases/43 assertions; l19 skip test 1 case/20 assertions; full l6 577/577 cases, 1,499,074 assertions; full l19 47/47 cases, 186,358 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_skip.py` 32 cases ALL_OK (25 HBD streams changed; 420_10 128x128 full chain 10,043 -> 4,033 bytes at q100, 1,124 -> 693 at q220; 8-bit, 4:4:4/4:2:2 controls and lossless byte-identical); 9 existing probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run with 0 failures. Full Release CTest 25/25 in 271.57 s; full Debug ASan CTest 25/25 in 1095.11 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 1, slice 2): the HBD low-delay P 4:2:0/mono re-rank now also searches the luma TX depths the ENC_MR TXS inter class admits for a 64x64 block (getEndTxDepth(64x64)=2 capped by interClassMaxDepthSq=1): depth 0 = one TX_64X64 DCT_DCT TU (32x32 compacted token domain), depth 1 = four TX_32X32 DCT_DCT luma TUs. `InterHbdRerankInput` gains `int txSearch`; `InterHbdRerankResult` gains `candHbdTxDepth`; `evaluateHbdLossy` takes `txDepth` and scores the chosen depth on the real HBD chain (depth-0 TX_64X64 log_scale 2 or four depth-1 TX_32X32 log_scale-1 TUs, recon SSE and per-TU coefficient bits); `skipSearch` composes per depth. The driver sets `hrIn.txSearch = 1`, copies `hr.candHbdTxDepth[hbdChosen]` to `blk.block_mi.tx_depth` (and `tileDecisions` / `F1FrameDecision`), and the 10-bit deblock mi-grid now carries the signalled `txDepth` instead of 0 (deblock level selection uses the block TX size). `encodeHbd10InterLeaf` honors `tx_depth` 0/1: depth 1 writes the TX_MODE_SELECT tx-size symbol 1 and four TX_32X32 luma TUs in `txOrg[64x64][inter]` order through `highbdFwdTxfmHb` / `quantizeFpHb` (log_scale 1) / `invTxfm2dAddHb32x32`; chroma stays TX_32X32; lossless and 4:4:4/4:2:2 keep depth 0. RED: `candHbdTxDepth` C2039 (lines 1445, 1451) and `txSearch` C2039 (line 1447). GREEN: l19 TX-search test 1 case/16 assertions (10/12-bit qindex-10 checkerboard picks depth 1 with lower SSE and cost); full l19 48/48 cases, 186,374 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_tx.py` 36 cases ALL_OK (14 HBD streams changed on high-frequency content where depth 1 wins; ramp, qp180/qp220 checker, lossless, 8-bit and 4:4:4/4:2:2 controls byte-identical); 10 probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run with 0 failures. Full Release CTest 25/25 in 277.71 s; full Debug ASan CTest 25/25 in 1071.77 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 1, slice 3): the lossy HBD low-delay P 4:2:0/mono re-rank rate now follows the reference `svt_aom_full_cost` decomposition (rd_cost.c:1349-1470). For a coded residual: rate = fastLumaRate + fastChromaRate + coefficient bits + `getTxSizeBits` for the chosen TX depth + `skipFacBits[0][0]`; the TX-size bits use the 64x64 decision cell's fresh zero neighbor TX context (miRow=miCol=0, up/left unavailable, above/left bsize 0, inter flags 0, mb_to_right/bottom_edge 0, TX_MODE_SELECT) via a new `hbdTxSizeBits` helper, and the skip-factor bits come from the same default inter rate tables the search uses. When every TU eobs to zero, the reference no-coefficient arm applies: rate = fastLumaRate + fastChromaRate + `skipFacBits[0][1]` and the leaf emits skip=1. With skipSearch the coded-residual skip option is RDCOST(lambda, fastLumaRate + fastChromaRate + `skipFacBits[0][1]`, predSse) (inter skip has no TX-size symbol bits) and is chosen only when strictly smaller than the non-skip RDCOST (reference `<`, replacing the earlier `<=`). `InterHbdRerankResult` gains `candHbdCoeffBits`; `evaluateHbdLossy` reports `blockHasCoeff` (any eob > 0 across luma and chroma). Lossless qindex == 0 keeps the real-plane WHT coefficient-bit model. Tests: rewrote the empty-residual skip test for the no-coeff fullCost arm (`HBD re-rank: zero-coefficient residual is coded as skip with the fullCost no-coeff rate`) and added `HBD re-rank: lossy rate follows the reference fullCost components` (oracle `getTxSizeBits` + `skipFacBits` from fresh default inter rate tables; checks the fullCost rate equality, fastChromaRate inclusion and strict-< skip on a coded high-frequency residual). RED: C2039 `candHbdCoeffBits` (lines 1370, 1477, 1480). GREEN: focused HBD cost tests 5 cases/124 assertions; full l19 49/49 cases, 186,410 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_cost.py` 68 cases ALL_OK (7 twelve-bit streams changed where the cost components flip marginal decisions: 420_12 ramp q100 342 -> 333 bytes, q180 289 -> 290, q220 263 -> 262; mono_12 ramp q180 199 -> 199, q220 184 -> 185; mono_12 checker q40 1,292 -> 1,129, q220 134 -> 134; all 10-bit, 8-bit, 4:4:4/4:2:2 controls and lossless byte-identical); 11 probes ALL_OK; proof-matrix part 3 (936 cases) and part 4 (1,392 cases) re-run with 0 failures. Full Release CTest 25/25 in 264.25 s; full Debug ASan CTest 25/25 in 1067.32 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 1/3, slice 4): the HBD 4:4:4/4:2:2 low-delay P leaf now also uses the HBD skip decision. The driver's HBD 4:4:4/4:2:2 branch sets `hrIn.skipSearch = 1` (chooseInterHbdCandidate already scores these candidates with the fullCost-aligned lossy rate and no-coefficient arm), copies `hr.candHbdSkip[hbdChosen]` to `blk.block_mi.skip` (and `tileDecisions` / `F1FrameDecision.skip`), and `encodeFrameInterZeroMvChromaHbd10Q` honors it: writes the skip flag through `writeSearchedInterLeafSymbols`, writes the TX_MODE_SELECT tx-size symbol with the skip context, and when skip=1 skips the luma TX_64X64 + chroma TX_32X32 residual chains (recon stays the prediction); lossless qindex == 0 and the 8-bit 4:4:4/4:2:2 leaf keep skip=0. The 10-bit deblock mi-grid and CDEF `blockSkip` grid already follow `tileDecisions[t].block_mi.skip`. Test: l19 `HBD 4:4:4/4:2:2 low-delay P: zero-residual P frame is coded as skip` (10/12-bit 4:4:4 and 4:2:2 64x64, P frame identical to frame-0 recon: F1FrameDecision.skip == 1, recon == source). RED: `test_forced_inter_driver.cpp(1625): CHECK( d1.skip == 1u )` values `CHECK( 0 == 1 )` for all four bd/format cases (`red_hbd_skip_444.log`). GREEN: focused 1 case/20 assertions; full l19 50/50 cases, 186,430 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_hbd_skip444.py` 74 cases ALL_OK (39 HBD 4:4:4/4:2:2 streams changed and mostly shrank, e.g. 422_10 ramp 128x128 q100 17,731 -> 5,155 bytes, 444_10 checker 128x128 q100 6,640 -> 3,638; 8-bit 4:4:4/4:2:2, 4:2:0/mono HBD and lossless controls byte-identical); 13 probes ALL_OK; proof-matrix part 3 (936 cases, 500.5 s) and part 4 (1,392 cases, 753.9 s) re-run with 0 failures. Full Release CTest 25/25 in 267.56 s; full Debug ASan CTest 25/25 in 1076.46 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 3, slice 5): the 8-bit 4:4:4/4:2:2 low-delay P re-rank now follows the reference `svt_aom_full_cost` lossy rate and decides skip on the real 8-bit planes. `InterRerankInput` gains `int skipSearch`; `InterRerankResult` gains `candCoeffBits` and `candSkip`; `evaluateLossy8` reports `blockHasCoeff` (any eob > 0 across luma and chroma TUs). For lossy qindex > 0, coded-residual rate = fastLumaRate + fastChromaRate + coefficient bits + `getTxSizeBits` for TX depth 0 with the 64x64 cell's zero neighbor TX context and TX_MODE_SELECT + `skipFacBits[0][0]` (via the shared `cellTxSizeBits` helper, renamed from hbdTxSizeBits); zero-coefficient blocks take the no-coefficient arm (fastLumaRate + fastChromaRate + `skipFacBits[0][1]`, skip=1); with skipSearch the skip option uses that skip rate and wins only when strictly cheaper. Lossless qindex == 0 keeps the real-plane WHT coefficient-bit model; luma TX depth stays 0 on this leaf. The driver's 8-bit 4:4:4/4:2:2 branch normalizes the proxy skip/tx_depth, sets `rrIn.skipSearch = 1`, copies `rr.candSkip[chosen8]` to `blk.block_mi.skip` and `F1FrameDecision.skip`, and `encodeFrameInterZeroMvChromaQ` honors skip (skip flag + TX_MODE_SELECT tx-size with the skip context, luma TX_64X64 + chroma TX_32X32 residual chains skipped when skip=1 so recon stays the prediction; lossless keeps skip=0). The 8-bit deblock mi-grid and CDEF `blockSkip` grid already follow `tileDecisions`. Tests: l19 `8-bit 4:4:4/4:2:2 low-delay P: zero-residual P frame is coded as skip` plus `8-bit re-rank: lossy rate follows the reference fullCost components` and `8-bit re-rank: zero-coefficient residual is coded as skip with the fullCost no-coeff rate`. RED: behavioral `CHECK( d1.skip == 1u )` values `CHECK( 0 == 1 )` for both formats (`red_8bit_skip_444.log`); C2039 `candSkip`/`candCoeffBits`/`skipSearch` (`red_8bit_cost_build.log`). GREEN: focused 5 cases/98 assertions; full l19 53/53 cases, 186,498 assertions; full l6 577/577 cases, 1,499,074 assertions; CLI 74/74 cases, 951,267 assertions; `probe_8bit_cost.py` 38 cases ALL_OK (17 eight-bit 4:4:4/4:2:2 streams changed and shrank, e.g. 444_8 ramp q180 6,060 -> 1,523 bytes, 422_8 checker 128x128 q100 12,739 -> 4,126; HBD, 8-bit 4:2:0/mono and lossless controls byte-identical); 14 probes ALL_OK; proof-matrix part 3 (936 cases, 490.6 s) and part 4 (1,392 cases, 732.0 s) re-run with 0 failures. Full Release CTest 25/25 in 267.94 s; full Debug ASan CTest 25/25 in 1078.77 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 1/3, slice 6): the HBD 4:4:4/4:2:2 low-delay P leaf now also runs the HBD TX-depth search and emits TX depth 1. The driver's HBD 4:4:4/4:2:2 branch sets `hrIn.txSearch = 1` (`chooseInterHbdCandidate` already evaluates depth 0 = one TX_64X64 luma TU vs depth 1 = four TX_32X32 luma TUs for any chroma geometry through `evaluateHbdLossy`, with chroma TX_32X32 TUs unchanged), copies `hr.candHbdTxDepth[hbdChosen]` to `blk.block_mi.tx_depth` and reports `F1FrameDecision.txDepth`; `tileDecisions` stores the signalled block so the 10-bit deblock txDepth grid follows it. `encodeFrameInterZeroMvChromaHbd10Q` derives `txDepth = (!skip && qindex != 0 && searched && searchedDecision->block_mi.tx_depth == 1) ? 1 : 0`, signals it through `writeSearchedInterLeafTxSize(w, BLOCK_64X64, txDepth, skip ? 1 : 0, 16, 16)`, and at depth 1 codes four TX_32X32 DCT_DCT luma TUs in `txOrg[64x64][inter]` order (HBD forward transform, `quantizeFpHb` with `log_scale` 1, per-TU `writeBlockCoeffs` at `oy/4, ox/4`, `invTxfm2dAddHb32x32` reconstruction) instead of the TX_64X64 compacted token chain; lossless qindex == 0 and the 8-bit 4:4:4/4:2:2 leaf keep TX depth 0. Test: l19 `HBD 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a high-frequency P residual` (10/12-bit 4:4:4 and 4:2:2 64x64, checkerboard +/-150*factor residual; `F1FrameDecision.skip == 0`, `txDepth == 1`, luma TU eobs > 0). RED: pre-slice depth-0-only leaf coded the checkerboard as skip (`CHECK( d1.skip == 0u )` values 1==0; `CHECK( d1.txDepth == 1u )` values 0==1, all four cases; `red_hbd_tx_444.log`). GREEN: focused 2 cases/40 assertions; full l19 54/54 cases, 186,518 assertions; l6 577/577, 1,499,074; CLI 74/74, 951,267; `probe_hbd_tx444.py` 72 cases ALL_OK (28 HBD 4:4:4/4:2:2 streams changed, e.g. 444_10 checker q40 5,325 -> 3,284 bytes, 444_10 ramp q100 7,429 -> 5,617, 444_10 noise q40 24,683 -> 31,145 as depth 1 codes high-frequency coefficients; 8-bit 4:4:4/4:2:2, HBD 4:2:0/mono and lossless controls byte-identical); 15 probes ALL_OK; proof-matrix part 3 (936 cases, 492.4 s) and part 4 (1,392 cases, 736.1 s) re-run with 0 failures. Full Release CTest 25/25 in 269.48 s; full Debug ASan CTest 25/25 in 1075.56 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 3, slice 7): the 8-bit 4:4:4/4:2:2 low-delay P leaf now also runs the TX-depth search and emits TX depth 1, mirroring the HBD leaf. `InterRerankInput` gains `int txSearch`; `InterRerankResult` gains `candTxDepth`; `evaluateLossy8` takes `int txDepth` and at depth 1 scores four TX_32X32 DCT_DCT luma TUs (raster order, `fwdTxfm2d32x32`, `quantizeFp32x32`, `invTxfm2dAdd32x32`, per-TU `txbEstimateCoeffBits` with cleared level/context buffers) beside the depth-0 TX_64X64 compacted token chain; chroma TX_32X32 TUs unchanged. `chooseInterCandidate` (lossy qindex > 0) loops the depths 0..`in.txSearch ? 1 : 0`, takes `cellTxSizeBits(me, td, refFrame, true)` for the chosen depth and keeps the cheaper RDCOST option (skip reports depth 0). The driver's 8-bit 4:4:4/4:2:2 branch sets `rrIn.txSearch = 1`, copies `rr.candTxDepth[chosen8]` to `blk.block_mi.tx_depth`, and `F1FrameDecision.txDepth` reports it; `tileDecisions` stores the signalled block so the 8-bit deblock txDepth grid follows it (the CDEF blockSkip grid already follows the signalled skip). `encodeFrameInterZeroMvChromaQ` derives `txDepth = (!skip && qindex != 0 && searched && searchedDecision->block_mi.tx_depth == 1) ? 1 : 0`, signals it through `writeSearchedInterLeafTxSize(w, BLOCK_64X64, txDepth, skip ? 1 : 0, 16, 16)`, and at depth 1 codes four TX_32X32 DCT_DCT luma TUs in `txOrg[64x64][inter]` order (`fwdTxfm2d32x32`, `quantizeFp32x32`, per-TU `writeBlockCoeffs` at `oy/4, ox/4`, `invTxfm2dAdd32x32` recon); lossless qindex == 0 and depth 0 keep the existing chains. Tests: l19 `8-bit 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a high-frequency P residual` and `8-bit re-rank: TX search picks depth 1 when four TX_32X32 TUs beat one TX_64X64`. RED: on the pre-slice code the 8-bit leaf coded the checkerboard as skip (`CHECK( d1.skip == 0u )` values 1==0; `CHECK( d1.txDepth == 1u )` values 0==1, both formats; `red_8bit_tx_behavior.log`), and the new fields failed to compile (`red_8bit_tx_build.log`). GREEN: focused 3 cases/42 assertions; full l19 56/56 cases, 186,550 assertions; l6 577/577, 1,499,074; CLI 74/74, 951,267; `probe_8bit_tx.py` 38 cases ALL_OK (18 eight-bit 4:4:4/4:2:2 streams changed, e.g. 444_8 checker q100 6,962 -> 4,069 bytes, 444_8 checker 128x128 q100 25,069 -> 15,787, 422_8 checker 128x128 q100 4,126 -> 12,960, 444_8 noise q40 21,959 -> 27,970, 422_8 noise q40 12,259 -> 18,429; HBD, 8-bit 4:2:0/mono and lossless controls byte-identical); 16 probes ALL_OK; proof-matrix part 3 (936 cases, 506.1 s) and part 4 (1,392 cases, 757.7 s) re-run with 0 failures. Full Release CTest 25/25 in 268.75 s; full Debug ASan CTest 25/25 in 1078.63 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (steering item 3, slice 8): lossless qindex == 0 low-delay P now decides skip on the real planes and follows the reference fullCost lossless arms. Reference `svt_aom_full_cost` (rd_cost.c:1372, 1380-1415, 1409-1417) charges fastLumaRate + fastChromaRate + skip_factor_bits[0][skip] at lossless too (`svt_aom_tx_size_bits` returns 0 for a lossless segment, rd_cost.c:1754-1755), allows skip only when the block has no coefficients (`block_mi.skip = !block_has_coeff`, mode_decision.c:3819, adaptive_mv_pred.c:1463), and never skips a coded lossless residual. `estimateLosslessBits8` / `estimateLosslessBitsHbd` now also report `blockHasCoeff` (any WHT TU eob > 0); `chooseInterCandidate` and `chooseInterHbdCandidate` lossless arms price a coded residual at fastLumaRate + fastChromaRate + WHT coefficient bits + skipFacBits[0][0] (skip=0) and a zero-coefficient block at fastLumaRate + fastChromaRate + skipFacBits[0][1] (skip=1, coefficient bits dropped). The lossless emitters now honour skip=1: `encodeFrameInterQ` (8-bit 4:2:0/mono) no longer forces carrySkip=0 at qindex 0 and writes no WHT coefficients when the carried skip is set; `encodeHbd10InterLeaf`, `encodeFrameInterZeroMvChromaQ` and `encodeFrameInterZeroMvChromaHbd10Q` write skip=1 at lossless and skip their 4x4 WHT loops, leaving recon = prediction. A zero-residual lossless P frame is therefore signalled skip=1 with recon == source. Test: l19 `lossless low-delay P: zero-residual P frame is coded as skip` (8-bit 4:4:4/4:2:2 and 4:2:0/mono, 10/12-bit 4:2:0/mono and 4:4:4/4:2:2; flat keyframe + P source = frame-0 recon; `F1FrameDecision.skip == 1` and recon equals source); oracle tests `8-bit re-rank: lossless 4:4:4/4:2:2 candidates are scored by real-plane WHT bits` and `HBD re-rank: lossless 4:4:4/4:2:2 candidates are scored by real-plane WHT bits` now assert the fullCost lossless arms (fastChromaRate + skipFacBits; zero-coefficient candidate -> skip=1 with the skip rate). RED: `test_forced_inter_driver.cpp(1735)/(1822)/(1858): CHECK( d1.skip == 1u )` values `CHECK( 0 == 1 )` for all ten 4:4:4/4:2:2 and HBD 4:2:0/mono cases (8-bit 4:2:0/mono already reported skip=1 from the 8-bit full-RD path) (`red_lossless_skip_behavior.log`). GREEN: full l19 57/57 cases, 186,646 assertions; l6 577/577, 1,499,074; CLI 74/74, 951,267; `probe_lossless_skip.py` 22 static lossless cases ALL_OK (both decoders, recon == source; 22 streams changed: P-frame bytes 18 -> 15 for HBD and 8-bit 4:4:4/4:2:2, 16 -> 15 for 8-bit 4:2:0/mono) plus 6 moving lossless controls byte-identical; 17 probes ALL_OK; proof-matrix part 3 (936 cases, 508.3 s) and part 4 (1,392 cases, 759.1 s) re-run with 0 failures. Full Release CTest 25/25 in 268.40 s; full Debug ASan CTest 25/25 in 1075.07 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12g): one-pass CBR rate control now covers 10-bit and 12-bit sessions. `av1_gpu_enc_create` no longer refuses `bitrate != 0` when `bit_depth != 8`; the l15 pick entries (`pickKeyframeQindexCbr`, `pickPframeQindexAndLambdaCbr`) already take the session bit depth through their RC carriers and `lambdaAssign` (8/10/12-bit SAD lambda tables and rd-mult), so the keyframe and P-frame qindex picks were already bit-depth aware. In `emitLowDelayFrame` the HBD low-delay P path runs the 8-bit-downshifted proxy decision and re-ranks on the HBD planes; its 8-bit proxy `fullLambda` keeps the fixed-qp value `lowDelayPFullLambda(frameQIdx)` (the pick's MD lambda is consumed on the 8-bit path only), so an HBD CBR stream is byte-identical to the fixed-qp stream at the picked qindex, exactly like the fixed-qp path. CLI `--bitrate` help updated to 8/10/12-bit single-frame, all-intra multi-frame and low-delay P. P4-12e stays the design label for CRF (still refused: needs the TPL r0 state). Test: CLI `P4-12g: CLI --bitrate one-pass CBR 10-bit and 12-bit keyframe == --qp picked-q stream` (10-bit 128x128 4:2:0 and 12-bit 64x64 4:4:4, 1 Mbps == --qp 16 byte-identical) and `P4-12g: CLI --bitrate low-delay P 10-bit produces an RC-regulated stream` (4-frame 128x128 10-bit 4:2:0, gop 4, 1 Mbps accepted and differs from --qp 100); the old P4-12b refusal test drops the 10-bit refusal expectation. RED: both new cases failed on the pre-slice code (`test_cli.cpp` in the log: `(4666)` case `REQUIRE_EQ( runCli({... "--bitrate", "1000000"}), 0 )` values `REQUIRE_EQ( 4, 0 )`; `(4722)` low-delay P case same 4 vs 0), stderr `av1_gpu_cli: encode error: bitrate rate control is 8-bit only (P4-12b)`; 2 cases, 6 assertions, 2 failed (`red_hbd_cbr_behavior.log`). The tests were written as P4-12e and renamed P4-12g before commit (P4-12e is the CRF design label). GREEN: focused `P4-12g:*,P4-12b:*` 4 cases / 48,470 assertions; full CLI 76/76 cases, 958,142 assertions; full l19 57/57 cases, 186,646 assertions; full l6 577/577 cases, 1,499,074 assertions; `probe_hbd_cbr.py` 46 cases ALL_OK (24 keyframes across 8 HBD formats x 1/50/20 kbps; 18 low-delay P 4-frame cases across 8 formats; 4 all-intra multi-frame; every stream decoded by FFmpeg/libdav1d and libaom-av1 to the encoder recon; every 1 Mbps stream byte-identical to --qp 16; the 10-bit 4:2:0 keyframe at 50 kbps byte-identical to the picked --qp 93 stream; the 50 kbps low-delay P streams differ from both --qp 16 and --qp 100); 17 probes ALL_OK; proof-matrix part 3 (936 cases, 502.4 s) and part 4 (1,392 cases, 755.7 s) re-run with 0 failures. Full Release CTest 25/25 in 270.44 s; full Debug ASan CTest 25/25 in 1099.47 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12h): one-pass CBR low-delay P now carries a stateful RC session across frames. The per-call pick entries rebuilt the RC state every frame, so the buffer level never saw the bits actually spent and the P-frame target was independent of the stream history; at 1 Mbps the 8-frame 128x128 8-bit ramp and the 8-frame 10-bit noise low-delay P streams were byte-identical to the fixed --qp 16 stream (44,022 B and 150,930 B). `l15_rc::CbrSession` (rc_wiring.h/.cpp) now holds the reference RATE_CONTROL / rc_cfg / ppcs state: `cbrSessionInit` runs the reference rc_init once with the resolved CBR config defaults (under/over_shoot_pct 25, enc_handle.c:4539-4549; buffer 600/600/1000 ms, enc_settings.c:981-983); `cbrSessionPickKeyframe` / `cbrSessionPickPframe` pick over the carried state (`calcPframeTargetSizeOnePassCbr` reads the carried `rc.bufferLevel`; the P pick still assigns the MD lambda over the same state); `cbrSessionPostEncode` runs the reference `postencodeUpdate` + `updateRcCounts` with the frame's actual coded bits (`out.size() * 8`). `av1_gpu_enc.cpp` seeds the session at create for low-delay P + bitrate (`cbrStateful`) and updates it after every emitted frame (keyframes included). Keyframe-only and all-intra CBR keep the stateless single keyframe pick; keyframe CBR streams are byte-identical old vs new in the probe. Fix-forwards in the same slice: the CRF create refusal message is restored to the P4-12e design label (the P4-12g label cleanup had renamed it to P4-12g; regression test `P4-12e: CRF create refusal names the P4-12e design label`), and the CLI help text is corrected for the landed surface (8/10/12-bit 4:2:0/mono/4:4:4/4:2:2; searched 4:4:4/4:2:2 and 10/12-bit low-delay P leaves; full deblock/CDEF/restoration coverage; power-of-two tile grids and the low-delay P 64x64 tile grid; the stateful CBR session). Test: new l15 `stateful CBR session carries the buffer level and q history across low-delay P frames` (the carried first P pick equals the stateless entry; after two 70,000-bit overshoots the next carried pick rises above the q16 floor; a fresh session keeps the floor) and new CLI `P4-12h: CLI --bitrate low-delay P CBR regulates away from the fixed-qp floor` (8-frame 10-bit noise and 8-frame 8-bit ramp at --gop 4 --bitrate 1000000 must differ from and be smaller than the --qp 16 stream). RED: l15 build `error C2039: 'CbrSession': is not a member of 'l15_rc'` (red_cbr_state_l15_build.log); CRF label test `why.find("P4-12e")` false and `why.find("P4-12g")` == 35 (red_cbr_state_behavior.log); CLI stateful test `CHECK( bw != q16 )` failed with 65,590 vs 65,590 B (10-bit noise 4f) and 21,998 vs 21,998 B (8-bit ramp 4f), and the final 8-frame fixtures on the old CLI measured old CBR == --qp 16 (10-bit noise 8f 150,930 B; 8-bit ramp 8f 44,022 B) (red_cbr_state_behavior.log). GREEN: focused P4-12e:CRF*,P4-12h:* 2 cases / 20 assertions; all rate-control CLI tests 6 cases / 48,490 assertions; full l15 311/311 cases, 31,606 assertions; full CLI 78/78 cases, 958,162 assertions; l19 57/57, 186,646; l6 577/577, 1,499,074; `probe_cbr_state.py` 47 cases ALL_OK (12 keyframe cases byte-identical old vs new; 27 low-delay P format x bitrate cases; 8 larger-8-frame/noise cases; both FFmpeg/libdav1d and libaom-av1 decode every new stream to the encoder recon); fixed-qp probes re-run; proof-matrix part 3 (936 cases, 525.5 s) and part 4 (1,392 cases, 784.3 s) re-run with 0 failures. Full Release CTest 25/25 in 279.17 s; full Debug ASan CTest 25/25 in 1114.19 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12i): the reference CBR tuning knobs are now exposed through the C ABI and the CLI. `Av1GpuCfg` gains `undershoot_pct`, `overshoot_pct`, `max_intra_bitrate_pct` and `max_inter_bitrate_pct` (0 = unset -> the reference-resolved defaults 25 / 25 / 300 / 0; under/over_shoot_pct 25 from enc_handle.c:4539-4549, max_intra_bitrate_pct 300 and max_inter_bitrate_pct 0 from enc_settings.c:978-979; enc_settings.c:2264-2268 options). Create validates the ranges (under/overshoot 0..100, max-intra 0..1000, max-inter 0..100) and refuses tuning options when bitrate == 0 (CBR-only reference options); the resolved values thread through the l15 CBR builders, the stateless picks (`pickKeyframeQindexCbr`, `pickPframeQindexCbr`, `pickPframeQindexAndLambdaCbr` take four trailing tuning parameters) and the stateful session (`cbrSessionInit` stores them in its RcConfig). CLI adds `--undershoot-pct N`, `--overshoot-pct N`, `--max-intra-bitrate-pct N`, `--max-inter-bitrate-pct N` (usage error 2 outside the ranges, on non-integers, and when no --bitrate is active); the help text documents them. Defaults are unchanged: the probe reproduces the P4-12h baseline sizes and explicit reference-default values are byte-identical to the default runs (e.g. keyframe 10-bit 128x128 1 Mbps 6,654 B; low-delay P 420_10 4-frame ramp 1M/300k/50k 28,503 / 13,418 / 6,840 B; 420_8 ramp 300k/50k 16,976 / 6,972 B). Tests: new l15 `cbr tuning: max intra bitrate pct caps the keyframe target and moves the pick` (10-bit 128x128 1 Mbps: default q16, --max-intra-bitrate-pct 100 moves q above the floor; explicit 25/25/300/0 equals the default calls for the keyframe and P picks and lambda); new CLI `P4-12i: CLI --bitrate CBR tuning knobs and usage refusals` (keyframe 1M default vs --max-intra-bitrate-pct 100 differ and the capped stream is smaller; low-delay P 10-bit noise 8f 1M default vs --undershoot-pct 100 and --max-inter-bitrate-pct 50 differ; usage refusals 101/1001/101/abc/without --bitrate). RED: l15 build `error C2660: 'l15_rc::pickKeyframeQindexCbr': function does not take 12 arguments` (test_rc_wiring.cpp(267), (272)) and `pickPframeQindexAndLambdaCbr` does not take 14 arguments (279) (`red_cbr_tuning_l15_build.log`); CLI test `REQUIRE_EQ(runCli({... "--max-intra-bitrate-pct", "100"}), 0)` values 2 vs 0, stderr `av1_gpu_cli: unknown argument: --max-intra-bitrate-pct` (`red_cbr_tuning_behavior.log`). GREEN: focused P4-12i 1 case / 27 assertions; full l15 312/312 cases, 31,611 assertions; full CLI 79/79 cases, 958,189 assertions; l19 57/57, 186,646; l6 577/577, 1,499,074; `probe_cbr_tuning.py` 8 cases ALL_OK (decoder-verified with FFmpeg/libdav1d and libaom-av1); fixed-qp probes re-run; proof-matrix part 3 (936 cases, 514.7 s) and part 4 (1,392 cases, 769.2 s) re-run with 0 failures. Full Release CTest 25/25 in 279.09 s; full Debug ASan CTest 25/25 in 1111.27 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12j): frame-level global motion is wired into the production 8-bit 4:2:0/mono low-delay P multi-tile path (reference gm_level 2 for ENC_MR: CORNERS correspondence, search TRANSLATION..ROTZOOM, enc_mode_config.c:2555-2572; the reference estimates GM over the current source vs the reference picture's source input and writes the header differential against the reference picture's stored model, global_me.c:137-299, entropy_coding.c:3064-3097, pic_manager_process.c:831-833). global_me.h/.cpp: new `setGmControlsLevel2`; `estimateGlobalMotion` now sizes the correspondence and inlier buffers by `num_frm_corners` for CORNERS (was 64*b64TotalCount, which overflowed the heap on textured frames; reference global_me.c:344-353, 371) while the MV methods keep their 64-b64 sizing. inter_decision.h/.cpp: `InterDecisionInput` gains `gmPresetWmtype` / `gmPresetWmmat[6]`; a non-zero preset seeds the same state (gmApplied/gmGlobal, gmWmtype, icPcs, nsCtrls) the in-driver estimate seeds, so GLOBALMV injection and the wm[0] carrier use the frame model. stream_writer.h/.cpp: `FrameConfig` gains `refGmWmtype` / `refGmWmmat` and populates `pcs->ref_global_motion[1..7]` (write_global_motion's differential predictor). forced_inter_driver.cpp: `LowDelayPEncoder` keeps `prevSrcY` (previous source frame) and `prevGmWmtype/prevGmWmmat`; the 8-bit 4:2:0/mono P path estimates GM once per frame before the tile decisions (fast corner detect on the current source + estimateGlobalMotion over the full frame), passes the model as a preset to every tile decision, writes `frame.gmWmtype[1]/gmWmmat[1]` and `frame.refGmWmtype[1]/refGmWmmat[1]` (previous frame's model), and reports gmApplied/gmWmtype/gmWmmat on F1FrameDecision. Scope (named deviation): GM is applied on the square 2x2 and 4x4 tile grids (128x128, 256x256); the 64x64 no-filter single-tile path (golden-pinned), 4:4:4/4:2:2, HBD, and non-square / non-power-of-two grids (192x128, 128x256) keep the identity model; the ME-SAD level gate uses the zero-motion frame SAD as its total_me_sad proxy. Tests: l6 `P4-12j: gm_level 2 controls + CORNERS estimation recover a frame translation` (control set fields; 128x128 textured frame shifted (-4,-2) px yields numCorrespondences>0, applied=1, wmtype TRANSLATION, nonzero wmmat); l19 `P4-12j: a preset global-motion model injects a GLOBALMV candidate at the global MV` (mode 15 candidate at mv (-32,-16)); l19 `P4-12j: low-delay P 8-bit 4:2:0 estimates frame-level global motion` (128x128 shifted fixture: keyframe gmApplied=0; translated P frame gmApplied=1, gmWmtype=1). RED: l6 build `error C2039: 'setGmControlsLevel2': is not a member of 'pipeline'`; l19 build `error C2039: 'gmPresetWmtype': is not a member of 'pipeline::InterDecisionInput'`, `'gmPresetWmmat'`, `'gmApplied'/'gmWmtype': is not a member of 'l19_encoder::F1FrameDecision'` (`red_gm_build.log`, `red_gm_l19_build.log`). GREEN: focused l6 1 case / 18 assertions and l19 2 cases / 9 assertions; full l6 578/578 cases, 1,499,092 assertions; full l19 59/59, 186,655; l15 312/312, 31,611; CLI 79/79, 958,189; `probe_ldp_gm.py` 8 cases ALL_OK (old = CLI from c518858, `av1_gpu_cli_pre_gm.exe`): 128x128 and 256x256 translated 8-bit 4:2:0 and 128x128 mono translated change and both FFmpeg/libdav1d and libaom-av1 decode to the encoder recon (128x128 7,043 -> 6,527 B; 256x256 28,058 -> 25,901 B; mono 7,025 -> 6,506 B); static 128x128 (2,486 B), 4:4:4 (25,748 B), 10-bit 4:2:0 (18,230 B) and the out-of-scope 192x128 / 128x256 grids are byte-identical old vs new and decode; fixed-qp probes; proof-matrix part 3 (936 cases, 503.9 s) and part 4 (1,392 cases, 755.1 s) re-run with 0 failures. Full Release CTest 25/25 in 276.40 s; full Debug ASan CTest 25/25 in 1115.11 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12k, fix-forward of P4-12j): production frame-level GM now accepts TRANSLATION models only, and only on the tile grids verified to decode: 2x2 (128x128), 4x4 (256x256), 4x2 (256x128) and 2x1 (128x64). Found during P4-12j verification: rotated 128x128 content (a ROTZOOM model from the CORNERS estimation) decoded wrong with the decoders (34,259 byte diffs) because a nontranslational GLOBALMV MV is derived from the block's frame position (aom av1/common/mv.h gm_get_motion_vector lines 275-296) while each tile decision runs on 64x64 tile-local planes at origin (0,0); and the translation probe showed tile-prediction mismatches on the other grids (192x128 3x2, 128x256 2x4, 64x128 1x2, 320x192 5x3, 384x256 6x4). forced_inter_driver.cpp now gates the per-frame GM on `(gr.field.wmtype == TRANSLATION)` and `gmGridVerified = (sbCols==2&&sbRows==2)||(sbCols==4&&sbRows==4)||(sbCols==4&&sbRows==2)||(sbCols==2&&sbRows==1)`; ROTZOOM/AFFINE estimation results and all other grids keep the identity GM (byte-identical to the pre-GM streams) until the tile decisions carry the frame block origin. Tests: new l19 `P4-12k: production GM accepts TRANSLATION on the verified 4x2 grid and rejects ROTZOOM` (256x128 translated noise: gmApplied 1, gmWmtype 1; 128x128 4-degree rotated frame: gmApplied 0, gmWmtype 0). RED on 8b1cb49: `CHECK( d1.gmApplied == 1 )` values 0 vs 1 and `CHECK( d1.gmWmtype == 1 )` 0 vs 1 for the 256x128 4x2 case (grid was excluded); `CHECK( d1.gmApplied == 0 )` values 1 vs 0 and `CHECK( d1.gmWmtype == 0 )` 2 vs 0 for the rotated case (ROTZOOM accepted) (`red_gm_fix_behavior.log`; 1 case, 11 assertions, 4 failed). GREEN: focused l19 P4-12k:*,P4-12j:* 3 cases / 20 assertions; full l19 60/60 cases, 186,666 assertions; l6 578/578, 1,499,092; l15 312/312, 31,611; CLI 79/79, 958,189; `probe_ldp_gm.py` 14 cases ALL_OK (old = CLI from c518858): rotated 128x128 back to byte-identical (10,202 B) and decoding; translated 256x128 14,005 -> 12,920 B and 128x64 3,546 -> 3,287 B now change and decode with both decoders; 128x128 7,043 -> 6,527 B, 256x256 28,058 -> 25,901 B, mono 7,025 -> 6,506 B as before; static 2,486 B, 4:4:4 25,748 B, 10-bit 18,230 B, 192x128 10,536 B, 128x256 14,119 B, 64x128 3,617 B, 320x192 26,319 B, 384x256 42,031 B byte-identical and decoding; fixed-qp probes re-run; proof-matrix part 3 (936 cases, 514.5 s) and part 4 (1,392 cases, 770.6 s) re-run with 0 failures. Full Release CTest 25/25 in 280.87 s; full Debug ASan CTest 25/25 in 1121.21 s; GATE unchanged; FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12l): the restoration pass-2 low-delay P re-decision now uses the same frame-level GM preset as pass 1. When restoration is enabled, `lowDelayPEncodeMultiTile` runs a second pass that re-decides and re-emits the P tiles with the restoration state (`blk2`); that pass was still running `decideInterBlock64` without the GM preset, so for frames whose header carried the TRANSLATION model the pass-2 tile decisions were made under the identity GM and could pick a different mode than pass 1. `F1FrameDecision` gains `pass2GmApplied` / `pass2Mode` (the pass-2 tile-0 outcome; zero when no restoration pass ran), and the pass-2 re-decision now sets `in.gmPresetWmtype/gmPresetWmmat` exactly like pass 1. Test: new l19 `P4-12l: restoration pass-2 low-delay P re-decision uses the frame-level GM model` (128x128 translated noise, restoration on: pass1 gmApplied 1 / gmWmtype 1; pass2GmApplied 1; pass2Mode 15 GLOBALMV). RED (pre-fix pass-2 preset removed): `test_forced_inter_driver.cpp(3256): CHECK( d1.pass2Mode == 15 )` values 16 vs 15 (pass 2 chose a non-GLOBALMV mode); 1 case, 7 assertions, 1 failed (`red_gm_p2_behavior.log`). GREEN: focused l19 P4-12l:*,P4-12k:*,P4-12j:* 4 cases / 27 assertions; full l19 61/61 cases, 186,673 assertions; l6 578/578, 1,499,092; l15 312/312, 31,611; CLI 79/79, 958,189; `probe_ldp_gm.py` 14 cases ALL_OK and new `probe_ldp_gm_rest.py` 4 cases ALL_OK (old = CLI from c518858; restoration translated noise: 128x128 7,205 -> 6,638 B, 256x256 28,452 -> 26,342 B, deblock+CDEF+restoration 7,221 -> 6,656 B, all changed and decode with both FFmpeg/libdav1d and libaom-av1 to the encoder recon; static restoration 4,660 B unchanged and decodes); fixed-qp probes re-run; proof-matrix part 3 (936 cases, 513.2 s) and part 4 (1,392 cases, 767.6 s) re-run with 0 failures. Full Release CTest 25/25 in 281.15 s; full Debug ASan CTest 25/25 in 1121.39 s; GATE unchanged; FATE PASS 32 / FAIL 0. Not landed: extending frame-level GM to the 8-bit 4:4:4/4:2:2 searched leaf was explored in the same round and reverted (its streams changed but both decoders rejected them); 4:4:4/4:2:2 and HBD stay identity GM until that is diagnosed.
2026-12-31 update (P4-12m): frame-level TRANSLATION global motion now also runs for the 8-bit 4:4:4/4:2:2 low-delay P searched leaf on the verified tile grids (128x128, 256x256, 256x128, 128x64), and the encoder's reference-MV stack fills unused nearest/near slots with the global MV, matching the decoder (aom av1/common/mvref_common.c setup_ref_mv_list lines 776-784) and the reference encoder (SVT adaptive_mv_pred.c lines 644-646). Root cause of the earlier 4:4:4/4:2:2 GM decode failure: with a non-identity GM frame header a per-tile 64x64 block at tile origin has no neighbours, so the decoder's NEARESTMV decodes to the global MV; the encoder's gridAmvp built its MV stack under the identity model and a rerank winner carried NEARESTMV mv (0,0), so both decoders rejected the stream. `src/l6_pipeline/inter_grid_ctx.h/.cpp` adds gmWmtype/gmWmmat to GridAmvpInput and seeds gmParams[LAST_FRAME]; `src/l6_pipeline/inter_decision.cpp` buildAmvp passes the explicit frame-level preset (production low-delay P paths); `src/l19_encoder/forced_inter_driver.cpp` enables the GM block for the 8-bit 4:4:4/4:2:2 leaf on the verified grids, presets its proxy decision, and reports gmApplied/gmWmtype/gmWmmat for 4:4:4/4:2:2. The estimated-GM 2x2 artifact grid driver keeps its pre-P4-12m stack behaviour (its committed dtrace5 golden rows measure refMvCount 0 / leaf 0 NEARESTMV mv 0). Tests: new l6 `P4-12m: gridAmvp fills empty LAST MV slots with the global MV` (identity 0; translation wmmat 131072/262144 -> MV 32,16); new l19 `P4-12m: 8-bit 4:4:4/4:2:2 low-delay P carries frame-level GM at the global MV` (4:4:4 and 4:2:2 translated noise: gmApplied 1, gmWmtype 1, mode 15 or 13, mv 32,16); P4-12l assertion updated to accept pass2Mode 15 or 13 (recaptured RED false with the pass-2 preset removed). RED: l6 compile error C2039 gmWmtype is not a member of GridAmvpInput (red_gm_mv_stack_compile.log); l19 `CHECK( d1.gmApplied == 1 )` 0 vs 1, `CHECK( d1.gmWmtype == 1 )` 0 vs 1, mode not 15/13, `CHECK( d1.mvX == 32 )` 30 vs 32, `CHECK( d1.mvY == 16 )` 14 vs 16; 16 assertions, 8 failed (red_gm_444_behavior.log). GREEN: focused l6 1 case/6 assertions (green_gm_mv_stack_l6.log); l19 P4-12l:*,P4-12m:* 2 cases/23 assertions (green_gm_p2_p4_12m.log); full l6 579/579, 1,499,098 (l6_after_gm_mv2.log); l19 62/62, 186,689 (l19_after_gm_mv2.log); l15 312/312, 31,611 (l15_after_gm_mv.log); CLI 79/79, 958,189 (cli_after_gm_mv.log). probe_ldp_gm_444.py 16 cases ALL_OK (probe_ldp_gm_444.log; old = CLI from c518858, new = current): 4:4:4 translated 128x128 85,526 -> 31,632 B, 256x256 364,474 -> 126,357 B, 256x128 163,796 -> 63,289 B, 128x64 27,814 -> 15,860 B, restoration 85,420 -> 31,692 B; 4:2:2 translated 128x128 55,925 -> 21,355 B, 256x256 236,747 -> 85,296 B, 256x128 106,805 -> 42,810 B, 128x64 18,080 -> 10,741 B, restoration 55,958 -> 21,403 B; static, rotated and 192x128 unchanged; every new stream decodes with both FFmpeg/libdav1d and libaom-av1 to the encoder recon. probe_ldp_gm.py 14 cases ALL_OK (the old 4:4:4 case expectation is now changed: 25,748 -> 11,035 B); probe_ldp_gm_rest.py 4 cases ALL_OK (restoration 128x128 7,205 -> 6,635 B, 256x256 28,452 -> 26,329 B, deblock+CDEF+restoration 7,221 -> 6,655 B, static 4,660 B unchanged and decodes); fixed-qp probes ALL_OK (probes_after_gm_mv.log). Proof-matrix part 3 (936 cases, 512.6 s) and part 4 (1,392 cases, 767.7 s) re-run in isolated output dirs: 0 failures (size3_all_gm5.log, size4_all_gm5.log). Full Release CTest 25/25 in 281.61 s (ctest_release_gm5.log); full Debug ASan CTest 25/25 in 1123.53 s (ctest_asan_gm5.log); GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12n): frame-level TRANSLATION GM now also runs for HBD (10/12-bit) low-delay P on the verified tile grids (128x128, 256x256, 256x128, 128x64), for 4:2:0/mono and 4:4:4/4:2:2. The HBD path estimates the model from the downshifted 8-bit luma of the current source vs the previous source (CORNERS, setGmControlsLevel2), presets it into both 8-bit downshifted proxy decisions, carries it in the HBD frame header (gmWmtype/gmWmmat LAST and the refGm delta chain) and reports gmApplied/gmWmtype/gmWmmat on F1FrameDecision. The HBD re-rank keeps the trace candidate at the global MV, and gridAmvp's preset ref-MV stack fill makes NEARESTMV/GLOBALMV agree with the decoder's global-MV default. `src/l19_encoder/forced_inter_driver.cpp`: lowDelayPEncodeFrame10 builds an 8-bit downshifted full-frame source plane, estimates GM once per P frame on the verified grids, seeds the presets in the 4:4:4/4:2:2 and 4:2:0/mono proxy decisions, writes the header GM/refGm fields, reports the model on result and stores prevSrcY/prevGm* at end of frame (reusing the 8-bit session state). Test: new l19 `P4-12n: HBD low-delay P carries frame-level GM at the global MV` (128x128 translated noise: 10-bit and 12-bit 4:2:0, 10-bit 4:4:4 and 10-bit 4:2:2; gmApplied 1, gmWmtype 1, mode 15 or 13, mv 32,16). RED: `CHECK( d1.gmApplied == 1 )` 0 vs 1, `CHECK( d1.gmWmtype == 1 )` 0 vs 1, mode not 15/13, `CHECK( d1.mvX == 32 )` 30 vs 32, `CHECK( d1.mvY == 16 )` 16/18 vs 16 for the four configurations; 1 case, 32 assertions, 16 failed (red_gm_hbd_behavior.log). GREEN: focused l19 P4-12n 1 case/32 assertions (green_gm_hbd_l19.log); full l19 63/63, 186,721 (l19_after_gm_hbd.log); l6 579/579, 1,499,098 (l6_after_gm_hbd.log); l15 312/312, 31,611 (l15_after_gm_hbd.log); CLI 79/79, 958,189 (cli_after_gm_hbd.log). probe_ldp_gm_hbd.py 23 cases ALL_OK (probe_ldp_gm_hbd.log; old = CLI from c518858, new = current): 10-bit 4:2:0 128x128 43,720 -> 16,341 B, 256x256 175,897 -> 65,153 B, 256x128 84,264 -> 32,635 B, 128x64 20,082 -> 8,200 B, restoration 43,817 -> 16,394 B; 12-bit 4:2:0 43,907 -> 16,313 B, restoration 43,979 -> 16,382 B; 10-bit mono 28,167 -> 11,079 B; 10-bit 4:4:4 92,719 -> 31,752 B, 256x128 179,171 -> 63,575 B, restoration 92,838 -> 31,843 B; 10-bit 4:2:2 60,030 -> 21,489 B, 256x128 116,428 -> 42,956 B, restoration 60,138 -> 21,556 B; static, rotated and 192x128 unchanged; every new stream decodes with both FFmpeg/libdav1d and libaom-av1 to the encoder recon. probe_ldp_gm.py 14 cases ALL_OK (10-bit 4:2:0 case now changed: 18,230 -> 8,195 B); probe_ldp_gm_444.py 16 cases ALL_OK; probe_ldp_gm_rest.py 4 cases ALL_OK; fixed-qp probes ALL_OK (probes_after_gm_hbd.log). Proof-matrix part 3 (936 cases, 513.3 s) and part 4 (1,392 cases, 767.8 s) re-run in isolated output dirs: 0 failures (size3_all_gm6.log, size4_all_gm6.log). Full Release CTest 25/25 in 282.00 s (ctest_release_gm6.log); full Debug ASan CTest 25/25 in 1127.85 s (ctest_asan_gm6.log); GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C); FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12o): TRANSLATION frame-level GM is enabled on every low-delay P 64x64 tile grid; the gmGridVerified restriction is removed in `lowDelayPEncodeMultiTile` (8-bit) and `lowDelayPEncodeFrame10` (HBD). The earlier out-of-scope grid mismatches (192x128 3x2, 128x256 2x4, 64x128 1x2, 320x192 5x3, 384x256 6x4) were the same P4-12m ref-MV stack bug: NEARESTMV candidates carried mv (0,0) while the decoder filled the empty nearest/near MV slots with the global MV. With the stack fill in place, both decoders accept the all-grid streams for 8-bit 4:2:0/mono/4:4:4/4:2:2 and HBD 10/12-bit. ROTZOOM/AFFINE still keep the identity model (they need the frame block origin and a full-frame warp window). Test: new l19 `P4-12o: translation GM on non-power-of-two tile grids (192x128, 3x2)` (8-bit 4:2:0, 10-bit 4:2:0, 8-bit 4:4:4 translated noise: gmApplied 1, gmWmtype 1, mode 15 or 13, mv 32,16). RED on a0b701a: `CHECK( d1.gmApplied == 1 )` 0 vs 1, `CHECK( d1.gmWmtype == 1 )` 0 vs 1, mode not 15/13 for all three kinds; `CHECK( d1.mvY == 16 )` 18 vs 16 (kind 0) and 14 vs 16 (kinds 1 and 2); 1 case, 24 assertions, 12 failed (red_gm_allgrid_behavior.log). GREEN: focused P4-12o,12n,12m,12l,12k,12j 7 cases/99 assertions (green_gm_allgrid_l19.log); full l19 64/64, 186,745 (l19_after_gm_allgrid.log); l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm.py 14 cases ALL_OK: out-of-scope shapes now change and decode: 192x128 10,536 -> 9,792 B, 128x256 14,119 -> 13,091 B, 64x128 3,617 -> 3,376 B, 320x192 26,319 -> 24,284 B, 384x256 42,031 -> 38,924 B; static and rotated unchanged. probe_ldp_gm_444.py 22 cases ALL_OK (4:4:4 192x128 142,773 -> 47,416 B, 128x256 170,361 -> 63,183 B, 64x128 35,010 -> 15,863 B, restoration 192x128 142,864 -> 47,496 B; 4:2:2 192x128 92,649 -> 32,005 B, 128x256 108,798 -> 42,689 B, 64x128 22,536 -> 10,761 B, restoration 192x128 92,747 -> 32,079 B). probe_ldp_gm_hbd.py 30 cases ALL_OK (10-bit 4:2:0 192x128 67,609 -> 24,440 B, 128x256 80,182 -> 32,536 B, 64x128 16,294 -> 8,204 B, restoration 192x128 67,721 -> 24,522 B; 10-bit 4:4:4 192x128 143,430 -> 47,681 B, 128x256 171,314 -> 63,462 B, restoration 192x128 143,552 -> 47,799 B; 10-bit 4:2:2 192x128 93,052 -> 32,210 B, 128x256 110,408 -> 42,902 B, restoration 192x128 93,203 -> 32,313 B). probe_ldp_gm_rest.py 5 cases ALL_OK (restoration 4:2:0 192x128 10,709 -> 9,963 B); fixed-qp probes ALL_OK (probes_after_gm_allgrid.log). Proof-matrix part 3 (936 cases, 507.5 s) and part 4 (1,392 cases, 758.8 s) re-run in isolated output dirs: 0 failures (size3_all_gm7.log, size4_all_gm7.log). Full Release CTest 25/25 in 282.00 s (ctest_release_gm7.log); full Debug ASan CTest 25/25 in 1131.93 s (ctest_asan_gm7.log); GATE unchanged (920,796 B / 442 lines, SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC); FATE PASS 32 / FAIL 0.
2026-12-31 update (P4-12p): ROTZOOM frame-level GM now runs on the 8-bit 4:2:0/mono low-delay P multi-tile path. The gm_level 2 CORNERS estimator already recovers ROTZOOM on rotated content; the encoder accepts it when the warped footprint of every 64x64 tile stays inside the tile's 128-px padded reference window (`ldpGmRotzoomFits`). Each tile decision keeps a TRANSLATION preset at the tile-centre global MV (the decoder's GLOBALMV MV for the block position) and every leaf is coded GLOBALMV; the emission (`encodeFrameInterQ` trailing `gmBorder`) predicts through the warp with the frame model expressed in the tile window's coordinates and the window base/origin, while the frame header carries the frame-coordinate ROTZOOM model (`gmWmtype` 2) and spells out the identity reference model for the header delta. AFFINE (not produced by gm_level 2), 4:4:4/4:2:2 and HBD stay TRANSLATION-only. probe_ldp_gm.py 22 cases ALL_OK (rotated 2x2/3x2/2x4/4x4/2x1, mono, textured chroma, restoration); both decoders match the encoder recon.
2026-12-31 update (P4-12q): ROTZOOM frame-level GM now also runs on the 8-bit 4:4:4/4:2:2 low-delay P leaf. The proxy decision keeps its translation preset at the tile-centre global MV and the leaf is emitted as GLOBALMV with the window model; the emission predicts through the warp on the real 4:4:4/4:2:2 planes via the new `pipeline::predictGmWarpWindowQ8` (`src/l6_pipeline/gm_warp_window.cpp/.h`, l17 `av1WarpPlane` on Y/U/V with the window base pointers, window model and real subsampling: 4:4:4 borders 128/128, 4:2:2 borders 64/128), bypassing the 4:2:0-only adapter warp arm; the 4:4:4/4:2:2 real-plane re-rank is skipped on ROTZOOM frames (skip=0, tx_depth=0 emitted). The large `EcFrameContext` frame-start snapshot and per-tile working contexts in both low-delay P multi-tile paths moved to the heap after the extra locals tipped the Release 1 MB stack (Debug ASan passed, Release l19 aborted with stack overflow; the heap fix restored both). probe_ldp_gm_444.py 30 cases ALL_OK: rotated 4:4:4 128x128 31,299 -> 8,007 B, 192x128 46,906 -> 11,973 B, 128x256 62,722 -> 15,915 B, restoration 31,352 -> 8,075 B; 4:2:2 128x128 31,297 -> 8,006 B, 192x128 46,903 -> 11,971 B, 128x256 62,719 -> 15,912 B, restoration 31,350 -> 8,073 B; all decode with both decoders to the encoder recon.
2026-12-31 update (P4-12r): ROTZOOM frame-level GM now also runs on the 10/12-bit (HBD) low-delay P leaf. The HBD GM block accepts wmtype 2 under the same ldpGmRotzoomFits footprint check and the same header-precision quantization as the 8-bit path (translation >> 10, alpha >> 1, signed subexp bounds); the 8-bit downshifted proxy decision keeps a TRANSLATION preset at the tile-centre global MV (ldpGmRotzoomPreset); on ROTZOOM frames the HBD real-plane candidate re-rank is skipped (proxy skip=0 / tx_depth=0 emitted), the leaf is forced to mode 15 GLOBALMV at the tile-centre MV with blk.wm[0] carrying the window model (ldpGmRotzoomWindowModel), and both pass-1 and restoration pass-2 emission pass gmBorder = kF1Border (128). Emission runs on the real uint16 planes: new `pipeline::predictGmWarpWindowHbd` (`src/l6_pipeline/gm_warp_window.cpp/.h`) drives the new l17 native 16-bit warp `highbdWarpPlane16` (`src/l17_inter/warped_motion.h/.cpp`, same integer arithmetic and ROTZOOM expansion/shear terms as highbdWarpPlane but over plain uint16 reference planes, so 10-bit and 12-bit share one path; the reference highbd warp reads the packed 8+2-bit form, which holds only 10-bit samples - named deviation). Window geometry matches the 8-bit helper (320x320 luma window; chroma 160x160 for 4:2:0, 320x320 for 4:4:4, 160x320 for 4:2:2; block origin gmBorder). `encodeFrameInterZeroMvChromaHbd10Q` and `encodeFrameInterHbd10Q` gained trailing gmBorder (default 0); the 4:2:0/mono leaf bypasses the 8-bit-only adapter warp arm for the windowed HBD warp. Release stack finding fixed in the same slice: `*out = InterRateTables{};` in buildDefaultInterRateTables materialized an ~850 KB temporary on the stack (measured frame 849,728 B) and the HBD re-rank chain tripped the Release 1 MB stack once the driver frame grew; zeroing in place with `std::memset(out, 0, sizeof(*out))` shrinks that function below 2 KB and emitted bits are unchanged. Tests: new l19 P4-12r (128x128 rotated 4 deg, 10-bit 4:2:0, 12-bit 4:2:0, 10-bit mono, 10-bit 4:4:4, 10-bit 4:2:2: gmApplied 1, gmWmtype 2, mode 15) and new l17 P4-12r (highbdWarpPlane16 equals the packed highbdWarpPlane on 10-bit planes for translation + two ROTZOOM models, luma and chroma, cropped block; 12 assertions). RED on 9bd58a4: l19 P4-12r 1 case, 35 assertions, 15 failed (each config gmApplied 0 vs 1, gmWmtype 0 vs 2, mode 16 vs 15). GREEN: l19 P4-12r 35/35; l17 twin 12/12; full l17 205/205, 167,885; l19 67/67, 186,802; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm_hbd.py 42 cases ALL_OK (rotated textured-chroma frames; both FFmpeg/libdav1d and libaom-av1 decode to encoder recon): 10-bit 4:2:0 50,620 -> 25,169 B, 12-bit 4:2:0 50,611 -> 25,168 B, 10-bit 4:2:0 restoration 50,696 -> 25,258 B, 12-bit 4:2:0 restoration 50,678 -> 25,247 B, mono 10-bit 31,392 -> 8,019 B, 4:4:4 108,461 -> 76,228 B, 4:2:2 70,233 -> 47,531 B, 4:4:4 restoration 108,580 -> 76,355 B, 4:2:2 restoration 70,326 -> 47,635 B, 4:4:4 3x2 grid 162,651 -> 114,140 B, 4:2:2 2x4 grid 140,836 -> 95,000 B; rotated static 4:2:0 15,752 B and 4:4:4 30,209 B unchanged; probe_ldp_gm.py 22 cases ALL_OK; probe_ldp_gm_rest.py 5 cases ALL_OK; probe_ldp_gm_444.py 30 cases ALL_OK; 16 legacy probes ALL_OK; part-3 (936 cases, 512.7 s) and part-4 (1,392 cases, 768.0 s) matrix reruns 0 failures in isolated output dirs; full Release CTest 25/25 in 282.02 s; full Debug ASan CTest 25/25 in 1133.55 s.
2026-12-31 update (P4-12s): ROTZOOM leaves now run the real-plane skip / TX-depth decision. P4-12q/P4-12r emitted ROTZOOM leaves with the proxy's normalized skip=0 / tx_depth=0 because the real-plane candidate re-rank was skipped; the re-rank now predicts the single eligible GLOBALMV single-reference candidate with the windowed warp on the real planes and runs the existing real-plane scoring on that prediction, so skip (lossy skip option and the lossless/no-coefficient arms) and luma TX depth 0/1 are decided on the real planes exactly like translation frames. `src/l6_pipeline/gm_warp_window.h/.cpp` gains `predictGmWarpWindowQ8Raw` (raw-pointer form of the 8-bit windowed warp; `predictGmWarpWindowQ8` forwards to it) and the HBD re-rank reuses `predictGmWarpWindowHbd`. `InterRerankInput` and `InterHbdRerankInput` gain `gmBorder`/`gmWmtype`/`gmWmmat[6]`; `evaluateCandidate8`/`evaluateHbdCandidate` restrict the gmBorder > 0 path to the GLOBALMV single-reference candidate (`mode 15`, `refFrame[0] == LAST`, not compound/motion-mode) and predict it with the windowed warp, leaving the adapter path unchanged for every other caller. `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit 4:4:4/4:2:2 pass-1 re-rank, the HBD 4:4:4/4:2:2 re-rank and the HBD 4:2:0/mono re-rank run on ROTZOOM frames too, passing the window model (`ldpGmRotzoomWindowModel`); after the winner is copied the leaf is kept GLOBALMV at the tile-centre MV with the window model while skip and tx_depth come from the real-plane scan; if the trace has no GLOBALMV candidate the previous forced skip=0/tx_depth=0 fallback remains; restoration pass-2 re-emits `tileDecisions` with the chosen skip/tx and the same windowed warp. Tests: new l19 P4-12s behavioral test (five configs: 8-bit 4:4:4, 8-bit 4:2:2, 10-bit 4:2:0, 10-bit 4:4:4, 10-bit 4:2:2; 128x128 smooth bilinear blob texture rotated 4 deg, qindex 255 with the qindex-derived 8-bit lambda; expects gmApplied 1, gmWmtype 2, mode 15 and skip 1 from the no-coefficient arm) and two oracle tests whose source is built by the windowed warp itself (HBD 4:2:0 mono and 8-bit 4:4:4/4:2:2; a translational predictor would see a non-zero residual; expects evaluated 1, SSE 0, skip 1, tx_depth 0). RED on 1d1d517: behavioral 1 case, 40 assertions, 5 failed (`d1.skip == 1` 0 vs 1 for all five configs; captured before the 8-bit test lambda was switched to the qindex-derived value - old code forces skip=0 regardless) and oracle compile RED C2039 (`gmBorder`/`gmWmtype`/`gmWmmat` not members). GREEN: P4-12s 3 cases, 58 assertions; full l19 70/70, 186,860; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189. probe_ldp_gm_444.py 30 cases ALL_OK: rotated 8-bit 4:4:4 128x128 31,299 -> 28,421 B, 192x128 46,906 -> 42,503 B, 128x256 62,722 -> 56,506 B, restoration 31,352 -> 28,474 B; 8-bit 4:2:2 31,297 -> 28,420 B, 46,903 -> 42,501 B, 62,719 -> 56,503 B, restoration 31,350 -> 28,472 B; rotated static 4:4:4 10,787 B and 4:2:2 10,784 B unchanged (the forced P4-12q output was 8,007 B because the skipped real-plane search suppressed the TX-depth/skip options; the leaf now makes the same real-plane decision as the 4:2:0 path); probe_ldp_gm_hbd.py 42 cases ALL_OK: rotated 10-bit 4:2:0 50,620 -> 45,662 B, 12-bit 4:2:0 50,611 -> 45,658 B, 10-bit 4:2:0 restoration 50,696 -> 45,732 B, 12-bit 4:2:0 restoration 50,678 -> 45,711 B, mono 10-bit 31,392 -> 28,514 B, 4:4:4 108,461 -> 96,726 B, 4:2:2 70,233 -> 68,030 B, 4:4:4 restoration 108,580 -> 96,830 B, 4:2:2 restoration 70,326 -> 68,112 B, 4:4:4 3x2 grid 162,651 -> 144,804 B, 4:2:2 2x4 grid 140,836 -> 135,741 B, rotated static unchanged; probe_ldp_gm.py 22 cases ALL_OK (rotated 8-bit 4:2:0/mono values unchanged); probe_ldp_gm_rest.py 5 cases ALL_OK; 16 legacy probes ALL_OK; part-3 (936 cases, 501.0 s) and part-4 (1,392 cases, 748.0 s) matrix reruns 0 failures in isolated output dirs; full Release CTest 25/25 in 283.17 s; full Debug ASan CTest 25/25 in 1117.64 s.
2026-12-31 update (P4-12t): public C ABI contract and CLI diagnostics refresh (documentation/diagnostic slice; no stream or decision change). `src/l20_api/include/cusv1/av1_gpu_enc.h` top contract block, `Av1GpuCfg` field comments (width/height, bitrate, crf, qp, chroma, bit_depth, deblock, cdef, restoration) and the create/send_frame/recon docs now describe the shipped 2026-12-31 surface (8/10/12-bit 4:2:0/mono/4:4:4/4:2:2 keyframes and low-delay P; generic keyframe grid DC_PRED/UV_DC_PRED leaves as a named limitation; searched low-delay P leaves with real-plane re-rank and skip/TX-depth decisions; TRANSLATION + ROTZOOM GM, AFFINE not produced; filters on all formats; one-pass CBR on 8/10/12-bit single-frame, all-intra multi-frame and low-delay P; crf/preset reserved; two-pass/one-pass VBR not wired); `tools/cli/cli_main.cpp` maintainer header, usage text and `--version` banner refreshed; `tools/cli/y4m_reader.cpp` unsupported-bit-depth diagnostic now names 8/10/12-bit 420/422/444/mono instead of the stale P4-10a 4:2:0 subset; stale internal contract comments in `src/l20_api/av1_gpu_enc.cpp` corrected; README 'what works' updated to 12-bit and low-delay-P filters. TDD: new CLI assertions in `P4-8: y4m frame reader` RED on 706035e (42 assertions, 2 failed: message lacked the shipped set, contained P4-10a); GREEN after the message fix (42/42). Full CLI 79/79 cases, 958,191 assertions (was 958,189); full Release CTest 25/25 in 259.21 s; full Debug ASan CTest 25/25 in 1094.30 s; GATE unchanged; FATE PASS 32 / FAIL 0. Probes/matrices were not re-run (no encoder path changed).
2026-12-31 update (P4-12u): switchable interpolation filter search on the 8-bit 4:2:0/mono low-delay P leaf (real bitstream change for that leaf; P2-15 IFS_MDS0 wired into the production multi-tile path). `src/l19_encoder/forced_inter_driver.h/.cpp`: `F1FrameDecision` gained `interpFilters`/`ifs` reporting; the 8-bit 4:2:0/mono pass-1 and restoration pass-2 decisions set `in.enableIfs = (gmBorder == 0) ? 1 : 0`; both emission calls pass the matching switchable flag; the 8-bit multi-tile P header sets `frame.interpolationFilter = (!chroma444 && !chroma422 && gmBorder == 0) ? 4 : 0` (SWITCHABLE); tile 0 reports the decided pack and `ifs`. `src/l6_pipeline/inter_emission.h/.cpp`: `writeSearchedInterLeafSymbols` gained trailing defaulted `interpolationFilter`/`interpFilters`/`gmWmtype` arguments and calls `entropy::writeMbInterpFilter` for the BLOCK_64X64 LAST_FRAME leaf when switchable. `src/l6_pipeline/pipeline.h/.cpp`: `encodeFrameInterQ` gained trailing defaulted `switchableInterp` and `frameGmWmtype`, threading the pack and the per-slot GM model into the searched leaf writer. `src/l19_encoder/tests/test_forced_inter_driver.cpp`: new `P4-12u: 8-bit low-delay P 4:2:0 selects switchable interpolation filters` test. ROTZOOM frames (`gmBorder > 0`), 4:4:4/4:2:2, 10/12-bit and the pinned legacy 64x64 plain path keep header 0 and write no filter symbol. RED (reporting-only step, `red_p4_12u_step1.log`): 1 case, 8 assertions, 5 passed / 3 failed (`d[1].ifs` 0 vs 1, `d[2].ifs` 0 vs 1, `d[1].interpFilters` 0 vs 65537); GREEN (4:2:0 blobs frame 1 pack 0x10001 = EIGHTTAP_SMOOTH both directions): 8/8; full l19 71/71 cases, 186,868 assertions; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191; 9 synthetic IFS streams decode equal to recon under FFmpeg/libdav1d and libaom-av1; GM probes 22/5/30/42 ALL_OK; 16 legacy probes ALL_OK; proof-matrix parts 3 and 4 re-run: 0 failures; Release CTest 25/25 in 273.11 s; Debug ASan CTest 25/25 in 1110.37 s; GATE unchanged; FATE PASS 32 / FAIL 0. Still regular-only: ROTZOOM, 4:4:4/4:2:2, HBD, legacy 64x64 plain path; dual filter off; TX types stay DCT_DCT only.
2026-12-31 update (P4-12v): switchable interpolation filter search on the 8-bit 4:4:4/4:2:2 low-delay P leaf (P4-12u wiring extended to the real 4:4:4/4:2:2 multi-tile leaf; bitstream change for those leaves). `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit 4:4:4/4:2:2 proxy decision sets `in.enableIfs = (gmBorder == 0) ? 1 : 0`; the 8-bit multi-tile P header now sets `frame.interpolationFilter = (gmBorder == 0) ? 4 : 0` (SWITCHABLE) for every format on that path (420/mono/444/422); the 4:4:4/4:2:2 tile-0 result reports `blk.block_mi.interp_filters` and `ifs`; the pass-1 and restoration pass-2 `encodeFrameInterZeroMvChromaQ` calls pass the switchable flag and frame GM wmtype. `src/l6_pipeline/pipeline.h/.cpp`: `encodeFrameInterZeroMvChromaQ` gained trailing defaulted `switchableInterp` and `frameGmWmtype`; its searched leaf symbol writer (and the forced fallback) pass the SWITCHABLE mode (4), the decided pack and the per-slot GM model to `writeSearchedInterLeafSymbols`. `src/l19_encoder/tests/test_forced_inter_driver.cpp`: new `P4-12v: 8-bit low-delay P 4:4:4/4:2:2 selects switchable interpolation filters` test (both formats choose pack 0x10001 = EIGHTTAP_SMOOTH; `ifs == 1` on both P frames); `P4-12m` expectation updated: with IFS on, the 4:2:2 real-plane re-rank picks NEWMV (30,16) pack 0x10001 instead of the global-MV candidate while the frame-level GM model is still applied (`gmApplied == 1`, `gmWmtype == 1`); 4:4:4 keeps NEARESTMV (32,16) pack 0. ROTZOOM frames (`gmBorder > 0`), 10/12-bit and the legacy 64x64 plain path keep header 0. RED (`red_p4_12v_step1.log`): 1 case, 16 assertions, 10 passed / 6 failed (both formats: `d[1].ifs` 0 vs 1, `d[2].ifs` 0 vs 1, `d[1].interpFilters` 0 vs 65537); GREEN 16/16; full l19 72/72 cases, 186,888 assertions; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191; 6 synthetic 4:4:4/4:2:2 IFS streams (incl. restoration pass-2) decode equal to recon under FFmpeg/libdav1d and libaom-av1; GM probes 22/5/30/42 ALL_OK (static 4:4:4/4:2:2 streams change at unchanged size; expectation flags False -> True); 16 legacy probes ALL_OK; proof-matrix parts 3 and 4 re-run: 0 failures; Release CTest 25/25 in 270.04 s; Debug ASan CTest 25/25 in 1112.05 s; GATE unchanged; FATE PASS 32 / FAIL 0. Still regular-only: ROTZOOM, HBD, legacy 64x64 plain path; dual filter off; TX types stay DCT_DCT only.
2026-12-31 update (P4-12w): switchable interpolation filter search on the HBD (10/12-bit) low-delay P leaf (bitstream change for those leaves). `src/l19_encoder/forced_inter_driver.cpp`: both HBD proxy decisions (4:4:4/4:2:2 and 4:2:0/mono) set `in.enableIfs = (gmBorder == 0) ? 1 : 0`; the HBD frame header sets `frame.interpolationFilter = (gmBorder == 0) ? 4 : 0`; the HBD tile-0 results report `blk.block_mi.interp_filters` and `ifs` (4:4:4/4:2:2, and both the initial and post-rerank 4:2:0/mono reports); the pass-1 and restoration pass-2 `encodeFrameInterHbd10Q` and `encodeFrameInterZeroMvChromaHbd10Q` calls pass the switchable flag and GM wmtype. `src/l6_pipeline/pipeline.h/.cpp`: `encodeFrameInterHbd10Q`, `encodeHbd10InterLeaf` and `encodeFrameInterZeroMvChromaHbd10Q` gained trailing defaulted `switchableInterp`/`frameGmWmtype`; the HBD leaf symbol writers pass the SWITCHABLE mode (4), the decided pack and the per-slot GM array to `writeSearchedInterLeafSymbols`. `src/l19_encoder/tests/test_forced_inter_driver.cpp`: new `P4-12w: HBD low-delay P 10/12-bit selects switchable interpolation filters` test over 5 configs (10/12-bit 4:2:0, 10-bit mono, 10-bit 4:4:4, 10-bit 4:2:2). RED (`red_p4_12w_step1.log`): 1 case, 40 assertions, 25 passed / 15 failed (every config: `d[1].ifs` 0 vs 1, `d[2].ifs` 0 vs 1, `d[1].interpFilters` 0 vs 65537). GREEN (`green_p4_12w_l19.log`): 50/50 after choosing per-format content so the reported tile-0 pack is non-regular for both groups: 4:2:0/mono sine selects 0x20002 (MULTITAP_SHARP both directions); 4:4:4/4:2:2 smooth blobs select 0x10001 (EIGHTTAP_SMOOTH both directions); P frame 2 packs are legal and direction-equal. Full l19 73/73 cases, 186,938 assertions; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191; 9 synthetic HBD IFS streams decode equal to recon under FFmpeg/libdav1d and libaom-av1; HBD GM probe 42 ALL_OK (7 static HBD streams change at unchanged/1-byte-larger size; expectation flags False -> True); 420 22, rest 5, 444 30 ALL_OK; 16 legacy probes ALL_OK; proof-matrix parts 3 and 4 re-run: 0 failures; Release CTest 25/25 in 268.94 s; Debug ASan CTest 25/25 in 1113.57 s; GATE unchanged; FATE PASS 32 / FAIL 0. Still regular-only: ROTZOOM frames, legacy 64x64 plain path; dual filter off; TX types stay DCT_DCT only.
2026-12-31 update (P3-6d): multi-type transform search (TXT) is wired into the production 8-bit 4:2:0/mono low-delay P multi-tile leaf (bitstream change for that leaf). The P3-6b DCT-only fold in `src/l6_pipeline/md_core.cpp` is replaced by the full `tx_type_search` port (reference `product_coding_loop.c`, ENC_MR level-3 TXT controls: reduced_tx_set = 1, TXT group count 6, the depth-1/depth-2 inter group offsets, 15% inter SATD early exit, txt_rate_cost_th 250, early-exit coeff/dist thresholds, qp-based scaling off). Under the reduced-set inter ext-tx set (DCT_IDTX for TX_32X32) the depth-1 TX_32X32 TUs evaluate DCT_DCT and IDTX per TU; the TX_64X64 depth-0 arm, keyframes/intra, the pinned legacy 64x64 path, the 4:4:4/4:2:2 and HBD leaves and every other caller keep the DCT_DCT-only fold. `InterDecisionInput::enableTxt` gates the search per call; the 8-bit 4:2:0/mono pass-1 leaf and its restoration pass-2 re-decision both set it. Chroma follows the luma TU0 transform type (`blk.tx_type_uv`) on the carried emission and recon chains.
2026-12-31 update (P3-6e): multi-type transform search (TXT) is extended to the 8-bit 4:4:4/4:2:2 low-delay P multi-tile leaf (bitstream change for that leaf). The P3-6d full-RD TXT search stays on the 8-bit 4:2:0/mono leaf; for the 8-bit 4:4:4/4:2:2 leaf the proxy decision keeps its DCT-only fold and the real-plane 8-bit re-rank (`evaluateLossy8` in `src/l6_pipeline/inter_decision.cpp`) evaluates DCT_DCT and IDTX per lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls (rate-cost threshold 250, 15% inter SATD early exit, a non-DCT type with eob 0 is rejected, strict RDCOST with the IDTX symbol rate in the non-skip rate). `InterRerankInput::txtSearch` gates the search; `InterRerankResult::candTxType` reports the chosen luma types and the driver copies them into `blk.tx_type[0..3]`/`blk.tx_type_uv`. The emitter `encodeFrameInterZeroMvChromaQ` uses the chosen type for each depth-1 luma TU's transform, quantizer, tx-type symbol and inverse transform. Inter chroma follows the luma transform type at the chroma TU's origin (`av1_get_tx_type`): 4:4:4 chroma TUs map 1:1 to luma TU0..TU3; the 4:2:2 chroma TU at (0,32) maps to luma TU2. TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the pinned legacy 64x64 path, the HBD leaves and the proxy decision stay DCT_DCT. Restoration pass-2 for 4:4:4/4:2:2 reuses the pass-1 decided block and emits the same types the restoration drive filtered. The L19 encoder tests gain per-TU type reporting (`txTypeYTu[4]`, `txTypeUvTu[4]`).
2026-12-31 update (P3-6f): multi-type transform search (TXT) is extended to the HBD (10/12-bit) 4:2:0/mono low-delay P multi-tile leaf (bitstream change for that leaf). The P3-6d/P3-6e TXT searches stay on the 8-bit 4:2:0/mono (full-RD) and 8-bit 4:4:4/4:2:2 (real-plane re-rank) leaves; for the HBD 4:2:0/mono leaf the 8-bit downshifted proxy decision keeps its DCT-only fold and the HBD real-plane re-rank (`evaluateHbdLossy`) evaluates DCT_DCT and IDTX per lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls (rate-cost threshold 250, 15% inter SATD early exit, non-DCT eob 0 rejected, strict RDCOST with the IDTX symbol rate in the non-skip rate, HBD transform chain and raw HBD reconstruction SSE with `fullLambdaHbd`). `InterHbdRerankInput::txtSearch` gates it (only the HBD 4:2:0/mono leaf sets it); `InterHbdRerankResult::candHbdTxType` carries the per-TU types to `blk.tx_type[0..3]`/`blk.tx_type_uv`, and `encodeHbd10InterLeaf` emits them for each depth-1 luma TU and the single 4:2:0 chroma TU (which follows luma TU0). TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the legacy 64x64 path, the HBD 4:4:4/4:2:2 leaves and the proxy decision stay DCT_DCT. Restoration pass-2 reuses the pass-1 decided block and emits the same types the restoration drive filtered.
2026-12-31 update (P3-6g): multi-type transform search (TXT) is extended to the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P multi-tile leaf (bitstream change for that leaf). The P3-6d/P3-6e/P3-6f TXT searches stay on the 8-bit 4:2:0/mono (full-RD), 8-bit 4:4:4/4:2:2 (real-plane re-rank) and HBD 4:2:0/mono (HBD real-plane re-rank) leaves; for the HBD 4:4:4/4:2:2 leaf the 8-bit downshifted proxy decision keeps its DCT-only fold and the HBD real-plane re-rank (`evaluateHbdLossy`) evaluates DCT_DCT and IDTX per lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls (rate-cost threshold 250, 15% inter SATD early exit, non-DCT eob 0 rejected, strict RDCOST with the IDTX symbol rate in the non-skip rate, HBD transform chain and raw HBD reconstruction SSE with `fullLambdaHbd`). `hrIn.txtSearch = 1` is set on the HBD 4:4:4/4:2:2 real-plane re-rank; `InterHbdRerankResult::candHbdTxType` is carried into `blk.tx_type[0..3]`/`blk.tx_type_uv`, and `encodeFrameInterZeroMvChromaHbd10Q` emits each depth-1 luma TU with `searchedDecision->tx_type[ti]` and each chroma TU with the luma type at its origin (4:4:4 1:1 to luma TU0..TU3; 4:2:2 chroma TU0 -> luma TU0 and chroma TU1 (0,32) -> luma TU2). TX depth 0 (TX_64X64), lossless qindex 0, skip=1, keyframes/intra, the legacy 64x64 path and the non-searched path stay DCT_DCT. Restoration pass-2 reuses the pass-1 decided block and emits the same types the restoration drive filtered.
2026-12-31 update (P3-7a): intra multi-type transform search (TXT) is added on the 8-bit keyframe 16x16 and 8x8 lossy luma leaves (bitstream change for partial-edge keyframes: leaf16/leaf8 luma TUs can now select DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST or IDTX and signal it with the intra tx-type symbol). `encodeKeyframeGridLeaf16` (TX_16X16) and `encodeKeyframeGridLeaf8` (TX_8X8) call `chooseIntraLumaTxt<16/8>`; the search follows the reference `tx_type_search` under allintra ENC_MR `txt_level = 2`: the DTT4_IDTX set in reference group order, rate gate 250, fixed 20% intra SATD early exit, rejection of non-DCT eob 0, early distortion prune and strict RDCOST, with reconstruction-SSE `<< 4` distortion (MD stage 3 spatial SSE on), `txbEstimateCoeffBits` over the frame-start default keyframe rate tables, the pre-transform `transformTypeRateEstimation` gate, and the keyframe full lambda `rdliteLambda` (29,748 at qindex 100). The chosen type drives `writeBlockCoeffs`, the inverse transform and the reconstruction; keyframe chroma stays DCT_DCT. q0/lossless, 64x64 leaves, HBD keyframe leaves, the low-delay P leaves and the legacy 64x64 path are unchanged.
2026-12-31 update (P3-7b): intra multi-type transform search (TXT) is extended to the HBD (10/12-bit) keyframe 16x16 and 8x8 lossy luma leaves (bitstream change for HBD partial-edge keyframes: leaf16/leaf8 luma TUs can now select DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST or IDTX and signal it with the intra tx-type symbol). `encodeFrameKeyframeGridHbd10Q` builds the frame-start default keyframe rate tables and the HBD keyframe full lambda (`keyframeHbdLambda`, `full_lambda_md[1]` = 10-bit KEY_FRAME RD multiplier x16) once; `chooseIntraLumaTxtHb<16/8>` runs the same reference controls as P3-7a (allintra ENC_MR txt_level 2, DTT4_IDTX set and group order, rate gate 250, fixed 20% intra SATD early exit, non-DCT eob 0 rejected, early distortion prune, strict RDCOST) on the HBD chain (`highbdFwdTxfmHb`, `quantizeFpHb`, `invTxfm2dAddHb`, HBD reconstruction SSE << 4, `txbEstimateCoeffBits` with the same default tables; TX_8X8 reduced DTT4_IDTX rate row 0). The chosen type drives the luma `writeBlockCoeffs` tx-type symbol, the inverse HBD transform and the reconstruction. Keyframe chroma, 64x64 leaves (HBD included), lossless q0, the 8-bit keyframe leaves, the low-delay P leaves and the legacy 64x64 path are unchanged. No committed artifact changed; conformance matrix stays PASS 72 / FAIL 0 / SKIP 0.
2026-12-31 update (P3-8a): intra luma mode search is added on the 8-bit keyframe 8x8 lossy leaves (bitstream change for keyframe geometries with 8x8 leaves, i.e. dimension residues 8 or 24 mod 64; no committed artifact has 8x8 leaves). `encodeKeyframeGridLeaf8` calls `chooseIntraLumaMode8`, which evaluates the 13 luma modes with the 7 angle deltas for directional modes (V_PRED..D67_PRED), using the reconstructed neighbour edges and decided neighbour modes, the P3-7a TXT search with `lumaMode = candidate`, and a reference-shaped luma RD cost (mode symbol + angle-delta symbol + filter-intra flag estimate for DC + coefficient/tx-type bits, reconstruction SSE << 4, keyframe lambda). The chosen mode/angle drive `writeKfLumaMode`, the predictor and reconstruction, the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row and the filter-intra flag; per-mi `modeAbove`/`modeLeft` arrays carry the decided modes. Keyframe 16x16/64x64 leaves, HBD keyframe leaves, keyframe chroma and the legacy 64x64 path keep DC_PRED.



2026-12-31 update (P3-8b): intra luma mode search is extended to the 8-bit keyframe 16x16 lossy leaves (bitstream change for 8-bit keyframes with 16x16 leaves, i.e. dimension residues 16 or 48 mod 64: the two committed partial-edge artifacts 176x144 and 1280x720 were re-baselined). `encodeKeyframeGridLeaf16` now calls `chooseIntraLumaMode<16>` (the P3-8a 8x8 search templated over B): 13 luma modes with the 7 angle deltas for the directional modes (V_PRED..D67_PRED at BLOCK_16X16), predictor from the reconstructed above/left edges, above-left corner and decided neighbour modes, P3-7a TXT search with `lumaMode = candidate`, and RD cost mode symbol + angle-delta symbol + filter-intra flag estimate (DC only, `filter_intra_cdfs[BLOCK_16X16]`) + coefficient/tx-type bits over reconstruction SSE << 4 with the keyframe lambda. `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` mirror the reference `svt_aom_intra_has_top_right`/`svt_aom_intra_has_bottom_left` availability tables (sb_size 64, PARTITION_NONE, one BxB transform, tile-relative top/left, has_tr/has_bl Z-order tables); the 8x8 and 16x16 leaves gather the above-right and bottom-left reference pixels and pass the counts to `buildIntraPredictors`, which also fixes the latent above-right gap in the P3-8a 8x8 directional candidates. The chosen mode/angle drive `writeKfLumaMode(BLOCK_16X16)`, the predictor and reconstruction, the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row and the filter-intra flag (only allowed for DC_PRED); per-mi `modeAbove`/`modeLeft` cover the 4x4 mi span. Keyframe 64x64 leaves, HBD keyframe leaves, keyframe chroma and the legacy 64x64 path keep DC_PRED.



2026-12-31 update (P3-8c): intra luma mode search is extended to the HBD (10/12-bit) keyframe 8x8 lossy leaves (bitstream change for HBD keyframes with 8x8 leaves, i.e. dimension residues 8 or 24 mod 64; no committed artifact has HBD 8x8 leaves, so committed artifacts, the conformance matrix doc and tests/goldens are unchanged). `chooseIntraLumaTxtHb<B>` gains optional `lumaMode`/`coeffBitsOut`/`sseOut` (leaf16/leaf64 keep the DC default); `IntraModeChoiceHb<B>`/`chooseIntraLumaModeHb<B>` evaluate the 13 luma modes and the 7 angle deltas for the directional modes (V_PRED..D67_PRED at BLOCK_8X8) with `intra::buildIntraPredictorsHigh` from the reconstructed above/left edges, aboveLeft and the decided neighbour modes using the reference above-right/bottom-left counts from `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` at single-tile bounds, the mode-aware HBD TXT search, and the RD cost mode symbol + angle-delta symbol + filter-intra flag estimate (DC only, `filter_intra_cdfs[BLOCK_8X8]`) + coefficient/tx-type bits over reconstruction SSE << 4 with the HBD keyframe full lambda. The chosen mode/angle drive `writeKfLumaMode(BLOCK_8X8)`, the HBD predictor and reconstruction (`invTxfm2dAddHb`), the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row and the filter-intra flag; per-mi `modeAbove`/`modeLeft` are reset at frame start, HBD leaf64/leaf16 read the actual neighbour modes and record DC_PRED. A no-neighbour full-frame 8x8 leaf now legitimately picks SMOOTH_PRED over DC+filter-intra flag, so the two P3-7b full-frame 8x8 TXT tests moved onto the 72x72 tile oracle with their IDTX/DCT_DCT expectations unchanged.



2026-12-31 update (P3-8d): intra luma mode search is extended to the HBD (10/12-bit) keyframe 16x16 lossy leaves (bitstream change for HBD keyframes with 16x16 leaves, i.e. dimension residues 16 or 48 mod 64 such as 80x80, 128x96, 176x144, 88x72; no committed artifact has HBD 16x16 leaves - the only committed HBD artifact is the 128x128 64x64-leaf keyframe - so committed artifacts, the conformance matrix doc and tests/goldens are unchanged). `encodeFrameKeyframeGridHbd10Q`'s leaf16 now calls the P3-8c templated `chooseIntraLumaModeHb<16>` instead of fixed DC_PRED; the frame prologue gains `filterIntraCost16` from the default `filter_intra_cdfs[BLOCK_16X16]`. The chosen mode/angle drive `writeKfLumaMode(BLOCK_16X16)`, the HBD predictor and reconstruction (`invTxfm2dAddHb` TX_16X16), the luma `writeBlockCoeffs` `intra_dir`, the UV mode CDF row (`writeUvMode(..., cflAllowed=1, luma_mode, UV_DC_PRED)`) and the conditional filter-intra flag, and update `modeAbove`/`modeLeft` over the 4x4 mi span; the q0/no-TXT-tables path keeps the DC + DCT_DCT fallback. The HBD 16x16 4:2:0 TXT tests keep passing unchanged (at no neighbours / flat 512 edges the 16x16 search still picks DC for the impulse and cosine residuals).



2026-12-31 update (P3-8e): intra luma mode search is extended to the HBD (10/12-bit) keyframe 64x64 lossy leaves through the new IntraModeChoiceHb64/chooseIntraLumaModeHb64. At 64x64 the luma transform is the single TX_64X64 DCT_DCT (DCTONLY: no tx-type symbol, no TXT search), filter-intra is not allowed, bottom-left is never available at sb 64, and above-right is available only when the leaf is not on the tile's top row and has pixels to its right (have_top && right_available). Candidate scoring: HBD predictor from the reconstructed above/left edges, aboveLeft and decided neighbour modes; visible-region residual -> highbdFwdTxfmHb TX_64X64 -> top-left 32x32 compacted raster -> quantizeFpHb(scan32, logScale 2) -> SSE via invTxfm2dAddHb64x64; coefficient bits from txbEstimateCoeffBits (TX_64X64 DCT_DCT, lumaMode = candidate, filterIntraMode 5, reducedTxSet true); rate = yModeFacBits + coefficient bits + angleDeltaFacBits; RDCOST(txtLambda, rate, sse << 4), strict <; ties keep the first. The chosen mode/angle drive writeKfLumaMode(BLOCK_64X64), the 16x16 mi span of modeAbove/modeLeft, the predictor/reconstruction, the luma writeBlockCoeffs intra_dir and the UV mode CDF row (cflAllowed = 0, UV_DC_PRED). The lossless leaf64 branch, the q0/no-TXT-tables fixed-DC fallback and chroma are unchanged. Bitstream change for HBD keyframes with 64x64 leaves: the single committed HBD artifact (128x128 4:2:0 10-bit q100, four 64x64 leaves) is re-baselined - structural_keyframe_10bit_128.obu 2,973 -> 2,898 B (sha CD76FB7D... -> D57C0BA453742B75D47B4DB1244239D985A72342BD07AB2068C53968937DFB15) and keyframe_10bit_128_recon.raw sha 56A84FFBE89E7F8501A4CF9E6B81F8D4EAB4E4FD421E751672A1E605187A8B90 -> F454D8818B32AF8B18578819D6C41985C08D7E2B822EDA5E6D435869A221595C; the P3-8d CLI reproduced the pre-change artifact byte-for-byte from the matrix fixture (hbd_128x128_10bit.y4m, 49,200 B, sha 38CD3FD6...).



2027-01-01 update (P3-8f): intra luma mode search is extended to the 8-bit keyframe 64x64 lossy leaves through the new IntraModeChoice64/chooseIntraLumaMode64. At 64x64 the luma transform is the single TX_64X64 DCT_DCT (DCTONLY: no tx-type symbol, no TXT search), filter-intra is not allowed, bottom-left is never available at sb 64, and above-right is available only when the leaf is not on the tile's top row and has pixels to its right (hasTop && px + 64 < tileX1, topRightPx = min(64, tileX1 - (px + 64))). Candidate scoring: 8-bit predictor from the reconstructed above/left edges, aboveLeft and decided neighbour modes; visible-region residual (vw = min(64, W - px), vh = min(64, H - py); partial leaves on 176x168 are 48x64/64x40/48x40 and on 176x144 48x64) -> fwdTxfm2d64x64 TX_64X64 -> top-left 32x32 compacted raster -> quantizeFp64x64Token(cbTok, qt, lscan32, qc, dq, &eob) -> SSE via invTxfm2dAdd64x64 over vw x vh; coefficient bits from txbEstimateCoeffBits (TX_64X64 DCT_DCT, lumaMode = candidate, filterIntraMode 5, reducedTxSet true); rate = yModeFacBits + coefficient bits + angleDeltaFacBits; RDCOST(g.txtLambda, rate, sse << 4), strict <; ties keep the first. The chosen mode/angle drive writeKfLumaMode(BLOCK_64X64), the 16x16 mi span of modeAbove/modeLeft, the predictor/reconstruction, the luma writeBlockCoeffs intra_dir and the UV mode CDF row (cflAllowed = 0, UV_DC_PRED). The lossless leaf64 branch, the q0/no-TXT-tables fixed-DC fallback and chroma are unchanged. A partial-leaf determinism bug was caught and fixed before the final re-baseline: the first helper scored the full 64x64 and read srcY out of frame on partial leaves, making the 176x168 CLI output nondeterministic (9986/9880/9661 B, then 9582/9590/9877/9591 B; old P3-8e CLI deterministic 9594 B sha A18F4FC3D6C7686A9AD89968B331CC833587186B991921A448AE1D9B83C17B47); scoring only the visible vw x vh region makes repeated runs byte-identical (176x168 9488 B sha FF3CFBFDAD3258D1508A5D67215AB396B042F6A6BAFD2C91DA6B1F3597041658, 176x144 7010 B). Bitstream change for 8-bit keyframes with 64x64 leaves: nine committed OBU+recon pairs are re-baselined and the 64x64 F0 4-frame pair is unchanged (658 B, legacy path); the P3-8e CLI reproduced all ten pre-change OBU and recon raw files byte-for-byte from the exact matrix fixtures.



2027-01-01 update (P3-8g): filter-intra mode search is added on the 8-bit keyframe 8x8 and 16x16 lossy luma leaves. chooseIntraLumaMode<B> appends the five FI candidates FILTER_DC..FILTER_PAETH after the regular 13 modes, matching inject_filter_intra_candidates (mode_decision.c:3298-3345); allintra ENC_MR filter_intra_level = 1 admits all five. Each candidate has luma mode DC_PRED, angle 0, the FI predictor from the same reconstructed edges, and the same TXT search through chooseIntraLumaTxt<B>'s new filterIntraMode argument: the tx-type rate row and TxbEstimateCtx use fimodeToIntradir[fi] (common_utils.c:33), luma mode stays DC_PRED. Rate = DC luma mode symbol + coefficient/tx-type bits + filter flag=1 + filter mode symbol (from the frame-start default CDFs); regular DC keeps flag=0. RDCOST(g.txtLambda, rate, sse << 4), strict <, regular candidates then FI 0..4. IntraModeChoice<B> gained filterIntra; emission uses writeFilterIntra and writeBlockCoeffs with the mapped intra direction; modeAbove/modeLeft and the UV mode CDF row follow DC_PRED; chroma stays UV_DC_PRED. The port's fimodeToIntradir[4] was PAETH_PRED (12); the reference and libaom map FILTER_PAETH_PRED to DC_PRED (0), so the table is fixed and pinned by a new l16 test and corrected tx-type oracle. HBD FI, lossless leaves, the legacy 64x64 path and all 64x64 leaves (FI not allowed above 32x32) are unchanged. No committed artifact changed. TDD: 3 new l6 tests (all five FI modes selected on 8x8 and 16x16 from exact FI-prediction target leaves; a coded FILTER_PAETH residual exercises the mapped tx-type context) and the l16 mapping test. RED l6 3 cases, 1,654 assertions, 1,615 passed / 39 failed; l16 2 cases, 21,893 assertions, 21,398 passed / 495 failed. GREEN full l6 605/605, 1,500,955 (was 602/602, 1,499,118); full l16 458/458, 7,402,982; l8 68/68, 11,585; l19 84/84, 187,244; l17 205/205, 167,885; l15 312/312, 31,611; CLI 79/79, 947,129. probe_p3_8g.py 24 cases plus 2 determinism re-checks, PROBE_OK (old = P3-8f CLI, new = P3-8g CLI; both decoders == recon on every case; all five FI modes selected on 8x8 and 16x16; target luma SSE -> 0; controls byte-identical).



2027-01-01 update (P3-8h): filter-intra mode search is extended to the HBD (10/12-bit) keyframe 8x8/16x16 lossy luma leaves. chooseIntraLumaModeHb<B> appends the five FI candidates FILTER_DC..FILTER_PAETH after the regular 13 modes; each has luma mode DC_PRED, angle 0, the HBD FI predictor via buildIntraPredictorsHigh(..., fi, false, bd) from the same reconstructed edges, and the HBD TXT search through chooseIntraLumaTxtHb<B>'s new filterIntraMode argument (mapped tx-type row fimodeToIntradir[fi]; luma mode stays DC_PRED). Rate = DC luma mode symbol + coefficient/tx-type bits + flag=1 (fic8[1]/fic16[1]) + filter mode symbol (filter_intra_mode_cdf); regular DC keeps flag=0. RDCOST(txtLambda, rate, sse << 4), strict <, regular candidates first then FI 0..4. IntraModeChoiceHb<B> gained filterIntra; lossy leaf16/leaf8 emission uses writeFilterIntra and passes the mapped intra direction to writeBlockCoeffs; modeAbove/modeLeft and the UV CDF row follow DC_PRED; chroma stays UV_DC_PRED. HBD lossless, HBD 64x64 and 8-bit paths unchanged. No committed artifact changed. TDD: 4 new l6 tests (10-bit 8x8/16x16 all five FI modes from exact-FI-prediction targets, 12-bit 8x8 f=4, coded FILTER_PAETH residual with eob>0), HBD oracle extended with readFilterIntra/FI/eobs/mapped intra direction. RED 4 cases, 699 assertions, 649 passed / 50 failed; GREEN focus 4 cases / 735 assertions; full l6 609/609, 1,501,801 (was 605/605, 1,500,955); l16 458/458, 7,402,982; l8 68/68, 11,585; l19 84/84, 187,244; l17 205/205, 167,885; l15 312/312, 31,611; CLI 79/79, 947,129. probe_p3_8h.py 27 cases + 2 determinism re-checks PROBE_OK (old = P3-8g CLI, new = P3-8h CLI; both decoders == recon; all five FI modes at 10-bit 8x8/16x16 and 12-bit 8x8; target SSE -> 0; controls byte-identical).



2027-01-01 update (P3-8i): independent chroma UV mode search is added on the 8-bit 4:2:0 keyframe 8x8 lossy leaves. `encodeKeyframeGridLeaf8`'s 4:2:0 lossy chroma now runs the reference independent chroma search (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734) on the 4x4 chroma block: 13 UV modes (UV_DC_PRED..UV_PAETH_PRED) with 7 angle deltas for the directional ones (61 candidates), chroma variance fast loop (`analysis::variance4x4`) with the reference stable selection sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when it is outside them (17), chroma predictor via `intra::buildIntraPredictorsUv` from the reconstructed chroma edges and the decided chroma neighbour UV modes (`uvModeAbove`/`uvModeLeft`), reference chroma top-right/bottom-left availability for the 4x4 block (`keyframeChroma420TopRight`/`keyframeChroma420BottomLeft`; `has_tr_4x4`/`has_bl_4x4` bitmaps), UV-derived tx type `getIntraUvTxType(uv, TX_4X4, 1)`, `fwdTxfm2d4x4`/`quantizeFp4x4`/`invTxfm2dAdd4x4`, chroma reconstruction SSE << 4, `txbEstimateCoeffBits` cb/cr coefficient bits, `getIntraUvFastRate` at the emitted luma row (DC_PRED for filter-intra candidates; CFL not searched) and `RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4)`; emission through `writeUvMode`, `writeUvAngleDelta` for directional UV modes and the chroma `writeBlockCoeffs` with the UV-derived tx type. 16x16/64x64 leaves, 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless stay UV_DC_PRED. No committed artifact changed (176x168 stays byte-identical). Tests: 6 new P3-8i tests in `test_p4_3_keyframe_grid.cpp` (V/H/PAETH copies, UV_V_PRED angle delta -3, coded non-DC chroma residual, 16x16/64x64 control); the read-back oracle records UV mode/angle and reads the 8x8 leaf's TX_4X4 chroma chain. RED `red_p3_8i_l6.log`: 6 cases, 1,121 assertions, 1,107 passed / 14 failed; GREEN focus 6/1,122; full l6 615/615, 1,501,776; l16 458/458; l17 205/205; l15 312/312; l8 68/68; l19 84/84; CLI 79/79. `probe_p3_8i.py` 16 cases plus 2 determinism re-checks PROBE_OK with both decoders == recon (target chroma SSE old 108/40/110 -> 0 for V/H/PAETH; 72x72/80x72 4:2:0 grids change; controls byte-identical). Release CTest 25/25 in 323.39 s; Debug ASan CTest 25/25 in 2010.76 s; GATE unchanged; FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-01 update (P3-8j): independent chroma UV mode search is extended to the 8-bit 4:2:0 keyframe 16x16 lossy leaves. `chooseKeyframeChroma420<DB>` generalizes the P3-8i search to the 8x8 chroma block of the 16x16 leaf (TX_8X8): 61 candidates, `variancePair8x8` fast loop with the reference stable sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsUv` 8x8 predictor, `getIntraUvTxType(uv, TX_8X8, 1)`, `fwdTxfm2d8x8`/`quantizeFp8x8`/`invTxfm2dAdd8x8`, chroma SSE << 4, `txbEstimateCoeffBits` at TX_8X8, `getIntraUvFastRate` at luma bsize BLOCK_16X16 and `RDCOST` with the keyframe lambda; `encodeKeyframeGridLeaf16` emits the UV mode, UV angle delta, chroma coefficients and recon. Fix-forwards: chroma top-right/bottom-left availability now uses the luma 8x8/16x16 helpers/tables (the reference `svt_aom_scale_chroma_bsize` leaves BLOCK_8X8/BLOCK_16X16 unchanged; the P3-8i 4x4-chroma-bsize port is removed) and a filter-intra luma winner uses the UV fast-rate row `fimode_to_intramode[fi]` instead of DC_PRED. Named re-baseline: the two committed 16x16-leaf artifacts are regenerated (keyframe_176x144 OBU 7,010 -> 6,936 B, keyframe_1280x720 OBU 230,706 -> 230,366 B; recon raws unchanged in size; libdav1d == libaom == recon; matrix doc refreshed, PASS 72 / FAIL 0 / SKIP 0). Tests: 6 new P3-8j cases plus the FI row test (16x16 V/H/PAETH copies, UV_V_PRED angle delta -3, coded TX_8X8 residual, 64x64 control, mapped FI row); RED `red_p3_8j_l6.log`: 11 cases, 3654 assertions, 5 failed cases / 14 failed assertions; FI row RED `red_p3_8j_firow.log`: 1 failed assertion; GREEN focus 12 cases / 4,028 assertions; full l6 621/621, 1,504,682; l16 458/458; l17 205/205; l15 312/312; l8 68/68; l19 84/84; CLI 79/79, 946,641. `probe_p3_8j.py` 25 cases plus 2 determinism re-checks PROBE_OK with both decoders == recon. Release CTest 25/25 in 329.03 s; Debug ASan CTest 25/25 in 2006.48 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-01 update (P3-8k): independent chroma UV mode search is extended to the 8-bit 4:2:0 keyframe 64x64 lossy leaves (32x32 chroma block, TX_32X32). The reference call site admits every sq_size < 128 block (product_coding_loop.c:9326, :9547), so `chooseKeyframeChroma420<DB>` is instantiated with DB = 32: 61 candidates, `variancePair32x32Rect` (two-buffer VAR(32,32) over Cb/Cr, visible chroma region only) fast loop with the reference stable sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsUv` 32x32 predictor, `getIntraUvTxType(uv, TX_32X32, 1)` = DCT_DCT (TX_32X32 is DCTONLY), `fwdTxfm2d32x32`/`quantizeFp32x32` (uscan32)/`invTxfm2dAdd32x32`, chroma SSE << 4, `txbEstimateCoeffBits` at TX_32X32, `getIntraUvFastRate` at luma bsize BLOCK_64X64/bwidth 64/bheight 64 and `RDCOST` with the keyframe lambda. Chroma availability: cfl_allowed 0 for 64x64 (rd_cost.c:483), UV mode symbol at `uv_mode_cdf[0][lumaRow]`, UV angle delta with BLOCK_64X64 (`av1_use_angle_delta` true), tile-limited top-right count `haveTR = hasTop && (px + 64) < tileX1`, `nTR = min(32, (tileX1 - (px + 64)) / 2)`, no bottom-left. Partial edge 64x64 leaves score only the visible chroma region (P3-8f luma-64 convention). `encodeKeyframeGridLeaf64` runs the search after the luma choice and emits the UV mode, UV angle delta, chroma coefficients and inverse-transform recon, updating `uvModeAbove`/`uvModeLeft` over the 8x8 chroma mi. Named re-baseline: seven committed 4:2:0 grid pairs change (grid_128x128 OBU 4,206 -> 4,107 B, grid_192x128 6,289 -> 6,128 B, grid_176x168 9,488 -> 9,043 B, keyframe_176x144 6,936 -> 6,802 B, keyframe_1280x720 230,366 -> 218,908 B, 128x128_tiles2 4,289 -> 4,201 B, 256x128_tiles4 8,512 -> 8,513 B; recon raws unchanged in size; libdav1d == libaom == recon; matrix doc refreshed, PASS 72 / FAIL 0 / SKIP 0); grid_128x64 is byte-identical old vs new and stays unchanged; grid_128x64_mono, the 64x64 F0 4-frame pair, 4:4:4/4:2:2, mono, lossless, HBD and gop 4 controls unchanged. Tests: the P3-8j 64x64 UV_DC_PRED control is replaced by 7 P3-8k cases (64x64 V/H/PAETH copies, UV_V_PRED angle delta -3, coded TX_32X32 residual, UV_D45_PRED top-right count, flat control); RED `red_p3_8k_l6.log`: 7 cases / 758 assertions, 1 passed / 6 failed, 740 passed / 18 failed; GREEN focus 7 cases / 758 assertions; full l6 627/627, 1,504,396; l16 458/458 (7,402,982); l17 205/205 (167,885); l15 312/312 (31,611); l8 68/68 (11,585); l19 84/84 (187,244); CLI 79/79 (927,092). `probe_p3_8k.py` 31 cases plus 2 determinism re-checks PROBE_OK with both decoders == recon. Release CTest 25/25 in 313.49 s; Debug ASan CTest 25/25 in 2056.76 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-01 update (P3-8l): CFL chroma search lands on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves. The grid chroma search now also competes UV_CFL_PRED against the independent winner (cfl_allowed 1; allintra ENC_MR cfl_level 1 -> itr_th 2, enc_mode_config.c:6469-6472; full-loop call product_coding_loop.c:6879-6885). Entropy (`src/l7_entropy/entropy.{h,cpp}`): `cfl_sign_cdf[8]` and `cfl_alpha_cdf[6][16]` (defaults cabac_context_model.c:335-346, COPY_CDF :790-791, counter reset :2057-2058), `writeCflAlphas`/`readCflAlphas` (entropy_coding.c:1060-1072; aom decodemv.c:150-176, called at :826-828 when UV_CFL_PRED is decoded), CFL_* macros identical to the l16 rate_est.h copies. `chooseKeyframeChroma420<DB>` (DB 4/8 only): AC from the leaf luma reconstruction via `mdc::cflLumaSubsampling420Lbd` + `mdc::subtractAverage`; DC base from the leaf predictor; `mdc::cflPredictLbd`; DCT_DCT `fwdTxfm2d4x4`/`8x8` -> `quantizeFp4x4`/`8x8` -> `invTxfm2dAdd4x4`/`8x8`; reconstruction SSE << 4; `txbEstimateCoeffBits` with `kComponentChromaCb`/`Cr` and fresh zeroed levels/coeff-context buffers; `md_cfl_rd_pick_alpha` (:3500-3631) over both planes, both nonzero signs and c = 0..15 with the itr_th = 2 early exit and `me.cflAlphaFacBits`; final both-plane eval at `mdc::cflIdxToAlpha`; `getIntraUvFastRate` with f.uvMode = UV_CFL_PRED, f.cflAlphaSigns, f.cflAlphaIdx, angleDelta 0; `cflCost = RDCOST(lambda, cflBits + uvRateCfl, cflDist << 4)`; independent keeps the leaf only when strictly cheaper (ties select CFL, check_best_indepedant_cfl :3850-3958). `encodeKeyframeGridLeaf16`/`8` reconstruct the luma leaf before the chroma search and emit `writeCflAlphas` after `writeUvMode` when UV_CFL_PRED wins; `writeUvAngleDelta` folds UV_CFL_PRED to DC_PRED (no angle symbol); chroma coefficients use uv2y(UV_CFL_PRED) = DC_PRED. 64x64 (DB 32, cfl_allowed 0), 8-bit 4:4:4/4:2:2, mono, HBD, lossless and the legacy 64x64 path unchanged. Named re-baseline of only 2 of the 8 committed grid pairs: structural_keyframe_176x144.obu 6,802 -> 6,802 B (sha 367EE3C5... -> 642BC861...; recon 38,016 B 753BE886... -> 992654C1...), structural_keyframe_1280x720.obu 218,908 -> 218,892 B (75EA4F00... -> D5104516...; recon 1,382,400 B 9EAB6897... -> 46CAB8F9...); grid_128x64, grid_128x128, grid_192x128, grid_176x168, 128x128_tiles2 and 256x128_tiles4 byte-identical old vs new and stay unchanged; libdav1d == libaom == recon; matrix doc refreshed, PASS 72 / FAIL 0 / SKIP 0. Tests: 6 new P3-8l cases in test_p4_3_keyframe_grid.cpp (16x16 CFL searched alphas U +4/V -3 -> sign 6 idx 0x32; zero-sign U plane -> sign 1 idx 0x03 with the U magnitude symbol omitted; 8x8 CFL U +3/V +2 -> sign 7 idx 0x21; coded residual under CFL with DCT_DCT chroma transforms; flat chroma with luma AC keeping the independent UV_DC_PRED winner; 64x64 leaf never selecting CFL), `CflTarget420`/`cflTarget420` oracle, `readCflAlphas` in the read-back, and a l7 CFL alpha round-trip/default/reset test; the P3-8j filter-intra fixture now selects UV_CFL_PRED (CFL cost 2,421,575 < independent 2,969,699) so its assertion changes from UV_V_PRED to UV_CFL_PRED and it no longer discriminates the mapped UV row (simulating the old DC row gives the same CFL winner). RED `red_p3_8l_l6.log`: 6 cases, 2 passed / 4 failed, 922 assertions, 828 passed / 94 failed; entropy RED compile error (`red_p3_8l_entropy_build.log`). GREEN focus 6 cases / 1,217 assertions; full l6 633/633, 1,505,617; l7 156/156 (109,012); l16 458/458 (7,402,982); l17 205/205 (167,885); l15 312/312 (31,611); l8 68/68 (11,585); l19 84/84 (187,244); CLI 79/79 (927,076). `probe_p3_8l.py` 28 cases plus 2 determinism re-checks PROBE_OK with both decoders == recon. Release CTest 25/25 in 334.32 s; Debug ASan CTest 25/25 in 2070.39 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases) / part 4 (1,392 cases) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-01 update (P3-8m): independent chroma UV mode search lands on the HBD (10/12-bit) 4:2:0 keyframe 16x16 lossy leaves. `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf16` now runs the reference independent chroma search (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734) on the 8x8 chroma block (TX_8X8), the HBD analog of P3-8j: 13 UV modes with 7 angle deltas for the directional ones (61 candidates), `analysis::temporal::highbd10Var8x8` (the `fn_ptr->vf_hbd_10` target, svt_aom_highbd_10_variance8x8_c, svt_psnr.c:146-163) fast loop over Cb/Cr with the reference stable sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsHigh` 8x8 HBD predictor from the reconstructed chroma edges and the new per-chroma-mi `uvModeAbove`/`uvModeLeft` (mapped through uv2y) with the luma-based `keyframeGridTopRightPx`/`BottomLeftPx` availability (P3-8m omitted the reference frame-edge clamp on these counts; P3-8n adds it), `getIntraUvTxType(uv, TX_8X8, 1)`, `highbdFwdTxfmHb` (TxfmParamHb TX_8X8, bd, isHbd 1) -> `quantizeFpHb` (scan8) -> `invTxfm2dAddHb` on Cb/Cr, chroma SSE << 4 and `txbEstimateCoeffBits` cb/cr bits, `getIntraUvFastRate` at luma bsize BLOCK_16X16 and `RDCOST(txtLambda, cb+cr+uvRate, SSE << 4)` with `keyframeHbdLambda(qindex)`, strict <. Emission: `writeUvMode(cfl_allowed = 1, luma mode, uvMode)` and `writeUvAngleDelta(BLOCK_16X16, uvMode, angle)` when chosen, chroma `writeBlockCoeffs(TX_8X8, BLOCK_8X8)` at `uv2y(uvMode)` with the UV-derived tx type, recon from the inverse transform, and `uvModeAbove`/`uvModeLeft` updated over the 2x2 chroma mi. HBD 64x64/8x8 4:2:0 leaves, HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths and the legacy 64x64 path stay UV_DC_PRED; CFL is not searched on HBD (named deviation: HBD CFL kernels not ported). No committed artifact changed (the committed 10-bit 128x128 artifact has four 64x64 leaves: CLI .obu byte-identical to structural_keyframe_10bit_128.obu 2,898 B, recon raw 49,152 B). Tests: 8 new P3-8m cases in `test_p4_10_hbd.cpp` plus the independent l7 read-back `readHbdChromaTile`, the `hbdChromaTarget420` oracle, `hbdChromaVBase` and `Run.fc`; RED `red_p3_8m_l6.log` 8 cases, 2 passed / 6 failed, 734 assertions, 716 passed / 18 failed; GREEN focus 8 cases / 734 assertions; full l6 641/641, 1,506,351 (was 633/633, 1,505,617). `probe_p3_8m.py` 18 cases plus 3 determinism re-checks, PROBE_OK (old = P3-8l CLI, new = P3-8m CLI; both decoders == recon): chrH16_C420p10 3,077 -> 2,993 B target chroma SSE 5,960 -> 0, chrPAETH16_C420p10 3,078 -> 2,993 B SSE 11,582 -> 0, chrH16_C420p12 3,154 -> 3,088 B SSE 61,952 -> 0; natural fixtures grid128x96_C420p10 6,160 -> 5,995 B, grid80x72_C420p10 2,824 -> 2,805 B, grid80x80_C420p10 3,225 -> 3,153 B, grid176x144_C420p10 14,047 -> 13,896 B, grid128x96_C420p12 6,291 -> 6,219 B; controls byte-identical (64x64-only HBD 10/12-bit, 72x72 10/12-bit, 128x64 10-bit, HBD 4:4:4/4:2:2/mono, lossless, 8-bit). Release CTest 25/25 in 312.13 s; Debug ASan CTest 25/25 in 2040.99 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases, 598.9 s) / part 4 (1,392 cases, 890.9 s) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-01 update (P3-8n): independent chroma UV mode search lands on the HBD (10/12-bit) 4:2:0 keyframe 8x8 lossy leaves (4x4 chroma block, TX_4X4), the HBD analog of P3-8i. New l9 primitive `analysis::temporal::highbd10Var4x4` (svt_psnr.c:180 HIGHBD_VAR(4, 4); same core and shifts; 1 new case / 8 assertions; full l9 378/378, 292,340). New `KeyframeChromaChoiceHb4` + `chooseKeyframeChroma420Hb4` in `src/l6_pipeline/pipeline.cpp`: 61 candidates (13 UV modes, 7 angle deltas for UV_V_PRED..UV_D67_PRED), `highbd10Var4x4` fast loop over Cb/Cr with the reference stable sort, full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsHigh` 4x4 HBD predictor from the reconstructed chroma edges and `uvModeAbove`/`uvModeLeft` (mapped through uv2y) with luma 8x8 availability clamped to the frame edge (`nTR = min(4, cw - (uvX + 4))`, `nBL = min(4, ch - (uvY + 4))`), `getIntraUvTxType(uv, TX_4X4, 1)`, `fwdTxfm2d4x4N2` -> `quantizeFpHb` (scan4) -> `invTxfm2dAddHb` on Cb/Cr, chroma SSE << 4 and `txbEstimateCoeffBits` cb/cr bits at TX_4X4, `getIntraUvFastRate` at luma bsize BLOCK_8X8 and the reference best_uv_mode row, `RDCOST(txtLambda, cb+cr+uvRate, SSE << 4)` with `keyframeHbdLambda(qindex)`, strict <. Emission: `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8` writes `writeUvMode(cfl_allowed = 1, luma mode, uvMode)` and `writeUvAngleDelta(BLOCK_8X8, uvMode, angle)` when chosen, chroma `writeBlockCoeffs(TX_4X4, BLOCK_4X4)` at `uv2y(uvMode)`, recon from the inverse transform, and updates `uvModeAbove[uvmiCol]`/`uvModeLeft[uvmiRow]`; the DC fallback resets both. Fix-forwards: the P3-8m `chooseKeyframeChroma420Hb` now clamps `nTR`/`nBL` to the frame edge and receives the mapped filter-intra UV row `fimodeToIntramode[fi]`; the old helper's 88x72 recon disagreed with libdav1d/libaom in 827 of 19,008 16-bit samples (old 72x88 matched at 0; the pre-clamp new search disagreed in 733 on 88x72 and 66 on 72x88) and the new CLI matches both decoders on both shapes. Unchanged: HBD 64x64 4:2:0, HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths (code untouched) and the legacy 64x64 path stay UV_DC_PRED; CFL is not searched on HBD; no committed artifact changed (128x128 10-bit CLI .obu 8,442 B old == new; committed recon control passes). Tests: 9 new P3-8n cases in `test_p4_10_hbd.cpp` plus `hbdChromaVBaseAt` and the clamped `hbdChromaTarget420`; 1 new l9 case; RED l9 compile error (`red_p3_8n_l9_build.log`); RED `red_p3_8n_l6.log` 7 cases, 1 passed / 6 failed, 907 assertions, 889 passed / 18 failed; GREEN focus P3-8m*+P3-8n* 17 cases / 1,955 assertions; full l6 650/650, 1,507,572 (was 641/641, 1,506,351). `probe_p3_8n.py` 23 cases plus 4 determinism re-checks, `cases=23 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8m CLI `av1_gpu_cli_p3_8m.exe`, new = P3-8n CLI `av1_gpu_cli_p3_8n.exe`; both libdav1d and libaom-av1 decode == recon on every new-CLI case; the old P3-8m CLI's 88x72 recon disagrees with both decoders and is recorded as old_ok=False in that one baseline row): 8x8-leaf HBD chroma targets chrH8_C420p10 OBU 1,304 -> 1,289 B target chroma SSE 876 -> 0; chrPAETH8_C420p10 1,306 -> 1,289 B SSE 1,116 -> 0; chrPAETH8_C420p12 1,353 -> 1,348 B SSE 400 -> 0; HBD 4:2:0 grids with 8x8 leaves change: grid72x72_C420p10 2,602 -> 2,575 B, grid72x72_C420p12 2,698 -> 2,685 B, grid80x72_C420p10 2,805 -> 2,775 B, grid88x72_C420p10 2,904 -> 2,872 B (old 88x72 recon mismatched both decoders in 827 of 19,008 16-bit samples; new recon == both), grid72x88_C420p10 3,098 -> 3,072 B, grid72x64_C420p10 2,403 -> 2,390 B, grid64x72_C420p10 2,373 -> 2,345 B; luma SSE unchanged in every case; controls byte-identical old vs new: grid128x96_C420p10 5,995 B, grid128x96_C420p12 6,219 B, grid80x80_C420p10 3,153 B, grid176x144_C420p10 13,896 B, grid128x128_C420p10 8,442 B, grid128x128_C420p12 8,498 B, grid128x64_C420p10 4,183 B, grid128x96_C444p10 17,685 B, grid128x96_C422p10 9,576 B, grid128x96_Cmono10 2,660 B, lossless 128x96_C420p10 24,244 B, 8-bit grid128x96_C420 5,956 B, 8-bit grid72x72_C420 2,589 B; determinism re-checks: chrH8_C420p10 1,289 B, chrPAETH8_C420p10 1,289 B, grid72x72_C420p10 2,575 B, grid80x72_C420p10 2,775 B. The committed 128x128 10-bit artifact stays byte-identical (four 64x64 leaves only; CLI .obu unchanged 8,442 B and the l6 64x64 control recon == committed keyframe_10bit_128_recon.raw; no committed artifact changed). Gates: Release CTest 25/25 in 312.27 s; Debug ASan CTest 25/25 in 2064.37 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases, 579.4 s) / part 4 (1,392 cases, 863.5 s) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-01 update (P3-8o): the 8-bit 4:2:0 keyframe 16x16-leaf chroma search clamps its top-right/bottom-left reference counts to the frame edge (fix-forward for P3-8j..P3-8l). `chooseKeyframeChroma420<DB>` now computes `nTR = haveTR ? min(DB, cw - (uvX + DB)) : 0` and `nBL = haveBL ? min(DB, ch - (uvY + DB)) : 0` for DB=4/8; DB=8 was the defect while DB=4 is defensive and DB=32 was already clamped (P3-8k); the oracle `chromaTarget420` mirrors the clamp. 2 new tests in `test_p4_3_keyframe_grid.cpp` (88x72 leaf 4 at (64,16) UV_D45_PRED target with clamped `nTR = 4`; 72x88 leaf 15 at (32,64) UV_D203_PRED target with clamped `nBL = 4`); RED `red_p3_8o_l6.log` 2 cases / 0 passed / 2 failed, 922 assertions / 917 passed / 5 failed; GREEN focus P3-8i..P3-8o 26 cases / 6,731 assertions; full l6 652/652, 1,508,494 (was 650/650, 1,507,572); l9 378/378, 292,340; other suites unchanged. `probe_p3_8o.py` 42 cases plus 4 determinism re-checks PROBE_OK: both libdav1d and libaom-av1 decode == recon for every new-CLI case; the 13 old P3-8n 8-bit shapes whose recon disagreed with both decoders (20..2,111 differing bytes) now match at 0; 15 streams change (those 13 plus 72x88 3,092 -> 3,093 B and 72x80 2,952 -> 2,953 B); all 21 8-bit 4:2:0 controls, 88x72 4:4:4/4:2:2/mono/lossless and HBD controls are byte-identical; no committed artifact changed. Gates: Release CTest 25/25 in 312.73 s; Debug ASan CTest 25/25 in 2019.83 s; GATE unchanged; FATE PASS 32 / FAIL 0; matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 (936 cases, 585.4 s) / part 4 (1,392 cases, 868.3 s) 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-01 update (P3-8p): independent chroma UV mode search now runs on the HBD (10/12-bit) 4:2:0 keyframe 64x64 lossy leaves (32x32 chroma block, TX_32X32, cfl_allowed 0), the HBD analog of P3-8k. `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf64` runs new `chooseKeyframeChroma420Hb32` (61 candidates; visible-region `highbd10Var32x32Rect` fast loop; 16+DC full loop; buildIntraPredictorsHigh 32x32; TX_32X32 DCT_DCT; `highbdFwdTxfmHb` -> `quantizeFpHb(scan32, 1024, logScale 1)` -> `invTxfm2dAddHb`; txbEstimateCoeffBits; getIntraUvFastRate at BLOCK_64X64; HBD keyframe lambda; SSE << 4; strict '<'), writes writeUvMode(0), writeUvAngleDelta(BLOCK_64X64), TX_32X32 chroma coefficients and visible-only recon, and updates uvModeAbove/Left over the 8x8 chroma mi. The committed 10-bit 128x128 artifact is re-baselined: `structural_keyframe_10bit_128.obu` 2,898 -> 2,831 B (sha D57C0BA4... -> 23F029C1...), `keyframe_10bit_128_recon.raw` sha F454D881... -> 39193726...; the old P3-8o CLI reproduces the old pair, and both libdav1d and libaom-av1 decode the new OBU to the new recon. 9 new P3-8p tests in `test_p4_10_hbd.cpp` (V/H/PAETH/angle +3/coded residual/12-bit V on 128x128 leaf 3; D45 top-right nTR = 32 on 192x128 leaf 4; flat 128x128 and flat partial-edge 104x72 DC controls) plus fixture fix-forwards (P3-8m 64x64 control replaced, P3-8n 80x72 leaf 0 now UV_H_PRED, P3-8m angle/coded-residual bases adjusted) and `readHbdChromaTile` generalized to the real SB grid; RED `red_p3_8p_l6.log` 9 cases 2 passed / 7 failed, 463 assertions 440 passed / 23 failed; GREEN `focus_p3_8mnp_l6.log` 25 cases / 2,392 assertions; full l6 660/660, 1,508,864 (was 652/652, 1,508,494); CLI 79/79 (926,841). `probe_p3_8p.py` 32 cases plus 4 determinism re-checks, `cases=32 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8o CLI, new = P3-8p CLI; both decoders == recon on every old and new case): 13 HBD 4:2:0 streams change (artifact 2,898 -> 2,831 B; target64V 3,616 -> 3,464 B; target64H 3,558 -> 3,463 B; target64PAETH 3,897 -> 3,464 B; grid104x72_C420p10 3,464 -> 3,444 B; grid72x104 4,612 -> 4,396 B; grid104x104 7,512 -> 7,263 B; grid128x128_C420p10 8,442 -> 8,240 B; grid192x128_C420p10 12,643 -> 12,309 B; grid64x128 4,393 -> 4,310 B; grid128x128_C420p12 8,498 -> 8,453 B; grid104x72_C420p12 3,506 -> 3,506 B; grid192x128_C420p12 12,701 -> 12,551 B), luma SSE unchanged; 19 controls byte-identical (including the six HBD 4:2:0 shapes 64x64, 72x72, 80x72, 88x72, 96x72 and 128x96 where DC remains the RD winner); determinism bytes 8,240 / 7,263 / 12,551 / 3,444. Gates: Release CTest 25/25 in 315.80 s; Debug ASan CTest 25/25 in 2060.22 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc regenerated: 10-bit artifact rows 2,898 -> 2,831 B and the P4-10a note updated); proof part 3 936 cases / 596.1 s and part 4 1,392 cases / 886.3 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 update (P3-8q): independent chroma UV mode search now runs on the 8-bit 4:4:4 keyframe 8x8 lossy leaves (8x8 chroma block at luma coordinates, TX_8X8). `encodeKeyframeGridLeaf8` runs the shared `chooseKeyframeChroma420<8>` with the new trailing `chroma444 = true` flag when `g.chroma444 && g.txtTables` (61 candidates; `variancePair8x8` fast loop; 16+DC full loop; `buildIntraPredictorsUv` 8x8; UV-derived tx type; `fwdTxfm2d8x8` -> `quantizeFp8x8(g.uscan8)` -> `invTxfm2dAdd8x8`; `txbEstimateCoeffBits`; `getIntraUvFastRate` at BLOCK_8X8 under the leaf's luma mode; keyframe lambda; SSE << 4; strict '<'), with the luma 8x8 availability tables and the P3-8o frame-edge clamp; it emits writeUvMode(cfl_allowed = 1), writeUvAngleDelta(BLOCK_8X8), TX_8X8 chroma coefficients and recon at uv2y(uvMode) and updates uvModeAbove/Left. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (`enc_intra_prediction.c:442-443`, `product_coding_loop.c:7466-7734`), so the 4:4:4 search is the 4:2:0 algorithm mapped to AV1-spec 4:4:4 geometry; CFL is not searched on 4:4:4 (lumaRecon nullptr, CFL block gated off). 8 new P3-8q tests in `test_p4_3_keyframe_grid.cpp` plus the `ChromaTarget444` oracle (72x72 leaf 17 V/H/PAETH copies, angle -3, +48 coded residual under a non-DC mode, flat DC control; 88x72 leaf 21 D45 with nTR = 8; 72x72 leaf 3 D203 with nBL = 8), and the 4:4:4 16x16/8x8 chroma output stride is fixed forward to `idx*4096` (matching the leaf-64 layout; `pipeline.h` documents it). RED `red_p3_8q_l6_final.log` (unmodified HEAD pipeline + final tests) 8 cases 1 passed / 7 failed, 2,924 assertions 2,320 passed / 604 failed: 582 `bad == 0` coefficient-slot mismatches from the old `idx*1024` 4:4:4 stores colliding with the leaf-64 layout on mixed grids, fixed forward to `idx*4096`, plus the 22 behavior failures; after that stride fix-forward alone (`red_p3_8q_l6_final_behavior.log`) 2,902 passed / 22 failed (old code emits UV mode 0 on the targets: V eobs 29/29, H 3/3, PAETH 8/8, angle 15/7, D45 40/40 + recon diff 113, D203 3/3 + recon diff 97); GREEN `green_p3_8q_l6.log` 8 cases / 2,924 assertions; full l6 668/668, 1,511,788 (was 660/660, 1,508,864); CLI 79/79 (926,841). `probe_p3_8q.py` 30 cases plus 4 determinism re-checks, `cases=30 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8p CLI, new = P3-8q CLI; both decoders == recon on every old and new case): 10 C444 streams change (grid72x72 7,319 -> 7,182 B; grid88x72 8,643 -> 8,437 B; grid72x88 8,663 -> 8,524 B; grid96x72 9,818 -> 9,669 B; grid104x72 11,958 -> 11,801 B; grid72x104 12,702 -> 12,561 B; grid88x88 10,248 -> 10,078 B; target8V/H 3,658 -> 3,584 B; target8PAETH 3,660 -> 3,584 B), luma SSE unchanged; 20 controls byte-identical; no committed artifact changed. Gates: Release CTest 25/25 in 331.37 s; Debug ASan CTest 25/25 in 2064.46 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 582.4 s and part 4 1,392 cases / 855.9 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 update (P3-8r): independent chroma UV mode search now runs on the HBD (10/12-bit) 4:4:4 keyframe 8x8 lossy leaves (8x8 chroma block at luma coordinates, TX_8X8). `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8` runs `chooseKeyframeChroma420Hb` with the new trailing `chroma444 = true` flag when `chroma444 && txtTables` (61 candidates; highbd10Var8x8 fast loop with the reference stable sort; 16+DC full loop; `buildIntraPredictorsHigh` 8x8 from the reconstructed 4:4:4 edges and above/left UV neighbour modes; `getIntraUvTxType(TX_8X8)` tx type; `quantizeFpHb` -> `invTxfm2dAddHb`; chroma SSE << 4; `txbEstimateCoeffBits`; `getIntraUvFastRate` at BLOCK_8X8 under the leaf's luma mode; HBD keyframe lambda; strict '<'), with the luma 8x8 availability tables and the P3-8o frame-edge clamp; it emits `writeUvMode(cfl_allowed = 0, ...)`, `writeUvAngleDelta(BLOCK_8X8)`, TX_8X8 chroma coefficients and recon at `uv2y(uvMode)` and updates `uvModeAbove`/`uvModeLeft`. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (`enc_intra_prediction.c:442-443`, `product_coding_loop.c:7466-7734`), so the 4:4:4 search is the 4:2:0 algorithm mapped to AV1-spec 4:4:4 geometry; CFL is not searched on the HBD path (no HBD CFL kernels). 9 new P3-8r tests in `test_p4_10_hbd.cpp` plus the `HbdChromaTarget444` oracle (72x72 leaf 17 V/H/PAETH copies on the steep base, angle -3, +192 coded residual under a non-DC mode, flat DC control; 88x72 leaf 21 D45 with nTR = 8; 72x72 leaf 3 D203 with nBL = 8; 12-bit V copy), with `runTxt`/`readHbdChromaTile` taking a trailing `chroma444` flag. RED `red_p3_8r_l6.log` (unmodified HEAD pipeline + final tests) 9 cases 1 passed / 8 failed, 1,214 assertions 1,184 passed / 30 failed (old HBD 4:4:4 leaf 8 emits UV mode 0: V 0 vs 1 eobs 29/29 diff 120, H 0 vs 2 eobs 3/3 diff 128, PAETH 0 vs 12 eobs 8/8 diff 121, angle 0 vs 1 and 0 vs -3 eobs 15/15 diff 118, coded residual mode 0, D45 0 vs 3 eobs 35/35 diff 123, D203 0 vs 7 eobs 10/10 diff 124, 12-bit V 0 vs 1 eobs 29/29 diff 128); GREEN `green_p3_8r_l6.log` 9 cases / 1,214 assertions; full l6 677/677, 1,513,002 (was 668/668, 1,511,788); CLI 79/79 (926,841). `probe_p3_8r.py` 40 cases plus 4 determinism re-checks, `cases=40 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8q CLI, new = P3-8r CLI; both libdav1d and libaom-av1 decode == recon on every old and new case): 13 HBD 4:4:4 streams change (grid72x72_C444p10 7,386 -> 7,256 B; grid88x72_C444p10 8,722 -> 8,504 B; grid72x88_C444p10 8,727 -> 8,599 B; grid96x72_C444p10 9,921 -> 9,761 B; grid104x72_C444p10 12,065 -> 11,920 B; grid72x104_C444p10 12,829 -> 12,694 B; grid88x88_C444p10 10,328 -> 10,157 B; grid72x72_C444p12 7,485 -> 7,419 B; grid88x72_C444p12 8,799 -> 8,724 B; grid72x88_C444p12 8,840 -> 8,768 B; target8V 3,700 -> 3,634 B; target8H 3,701 -> 3,634 B; target8PAETH 3,704 -> 3,634 B), luma SSE unchanged; 27 controls byte-identical; no committed artifact changed. Gates: Release CTest 25/25 in 314.72 s; Debug ASan CTest 25/25 in 2098.74 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 566.5 s and part 4 1,392 cases / 846.5 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 update (P3-8s): independent chroma UV mode search now runs on the 8-bit 4:4:4 keyframe 16x16 lossy leaves (16x16 chroma block at luma coordinates, TX_16X16), the remaining 8-bit 4:4:4 leaf size. `encodeKeyframeGridLeaf16` runs the shared `chooseKeyframeChroma420<16>` with the new trailing `chroma444 = true` flag when `g.chroma444 && g.txtTables` (new DB = 16 arm: local `variancePair16x16` fast loop; 16+DC full loop; `buildIntraPredictorsUv` 16x16 from the reconstructed 4:4:4 chroma edges and above/left UV neighbour modes; `getIntraUvTxType(TX_16X16)` tx type; `fwdTxfm2d16x16` -> `quantizeFp16x16(g.qt, g.lscan16)` -> `invTxfm2dAdd16x16`; chroma SSE << 4; `txbEstimateCoeffBits` at TX_16X16; `getIntraUvFastRate` at BLOCK_16X16/bwidth 16/bheight 16 under the leaf's luma mode; keyframe lambda; strict '<'), with the luma 16x16 availability tables (`keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` with lumaB = 16) and the P3-8o frame-edge clamp `nTR = haveTR ? min(16, cw - (uvX + 16)) : 0`, `nBL = haveBL ? min(16, ch - (uvY + 16)) : 0`; the CFL block stays gated to DB = 4/8. It emits `writeUvMode(cfl_allowed = 1, choice.mode, chosenUv)`, `writeUvAngleDelta(BLOCK_16X16, chosenUv, chosenAngle)` when `chromaChosen || chroma444Chosen`, per-plane TX_16X16 chroma coefficients (`g.lscan16`, `uvDir = uv2y(uvMode)`), stores them at `idx * 4096`, writes the recon from `crec` into `crecon` at (uvX, uvY) and updates `uvModeAbove`/`uvModeLeft` over the 4x4 chroma mi; the no-txtTables 16x16 DC fallback remains one TX_16X16 DCT_DCT TU per plane. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling (`enc_intra_prediction.c:442-443`, `product_coding_loop.c:7466-7734`), so the 4:4:4 search is the 4:2:0 algorithm mapped to AV1-spec 4:4:4 geometry; CFL is not searched on 4:4:4 (`lumaRecon` stays nullptr and the CFL block is gated off). 10 new P3-8s tests in `test_p4_3_keyframe_grid.cpp` plus the generalized `chromaTarget444` oracle (db = lumaB 8 or 16; kTr16/kBl16) and the 4:4:4 leaf-16 read-back taking the searched UV direction: 80x80 leaf 9 at (64,64) V/H/PAETH copies (V on the steep base `u = (x*25 + y*7 + 29) & 0xff`), angle -3 on V_PRED, +160 4x4-patch coded residual under a non-DC mode (a single +48 corner quantized to zero at qindex 100 and was raised to the 4x4 +160 patch), flat chroma under cosine-bump DC luma -> UV_DC_PRED, flat chroma under default H_PRED luma -> UV_H_PRED from the reference UV rate term (product_coding_loop.c:7710-7727; measured rates DC 1,348 bits vs H angle 0 1,182 bits), 96x80 leaf 5 at (64,32) D45 and D203 with full nTR/nBL = 16, and 88x80 leaf 17 at (64,64) D45 with the partial nTR = 8 clamp. RED `red_p3_8s_l6.log` (unmodified HEAD pipeline + final tests) 10 cases 1 passed / 9 failed, 2,296 assertions 2,267 passed / 29 failed (old 8-bit 4:4:4 leaf 16 emits UV mode 0: V 0 vs 1 eobs 121/121 diff 256, H 0 vs 2 eobs 21/21 diff 16, PAETH 0 vs 12 eobs 122/122, angle 0 vs 1 and 0 vs -3 eobs 153/153, coded residual mode 0, flat-under-H_PRED 0 vs 2, D45 96x80 0 vs 3 eobs 100/100 diff 454, D203 0 vs 7 eobs 34/34 diff 378, D45 88x80 0 vs 3 eobs 225/225 diff 458); the cosine-bump-luma flat DC control passed on the old DC-only 4:4:4 code. GREEN `green_p3_8s_l6.log` 10 cases / 2,296 assertions; full l6 687/687, 1,515,298 (was 677/677, 1,513,002); CLI 79/79 (926,841). `probe_p3_8s.py` 58 cases plus 4 determinism re-checks, `cases=58 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8r CLI, new = P3-8s CLI; both libdav1d and libaom-av1 decode == recon on every old and new case): 15 changed 8-bit 4:4:4 streams (grid80x80_C444 9,160 -> 8,932 B; grid96x80_C444 10,852 -> 10,436 B; grid72x80_C444 8,123 -> 7,969 B; grid88x80_C444 9,671 -> 9,359 B; grid80x96_C444 10,815 -> 10,461 B; grid96x96_C444 12,613 -> 12,059 B; grid128x96_C444 17,543 -> 17,004 B; grid88x72_C444 8,437 -> 8,319 B; grid72x88_C444 8,524 -> 8,379 B; grid96x72_C444 9,669 -> 9,442 B; grid88x88_C444 10,078 -> 9,774 B; grid104x88_C444 13,501 -> 13,275 B; target16V_C444 6,132 -> 5,970 B; target16H_C444 4,349 -> 4,248 B; target16PAETH_C444 4,387 -> 4,248 B), luma SSE unchanged; 43 controls byte-identical; no committed artifact changed. Gates: Release CTest 25/25 in 320.63 s; Debug ASan CTest 25/25 in 2117.63 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278...); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0 (doc unchanged); proof part 3 936 cases / 588.3 s and part 4 1,392 cases / 883.9 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 update (P3-8t): independent chroma UV mode search now runs on the HBD (10/12-bit) 4:4:4 keyframe 16x16 lossy leaves (16x16 chroma block at luma coordinates, TX_16X16), the remaining HBD 4:4:4 leaf size. `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf16` runs `chooseKeyframeChroma420Hb<16>` when `chroma444 && txtTables` (helper templated on `DB`: `highbd10Var16x16` fast loop, TX_16X16 `highbdFwdTxfmHb`/`quantizeFpHb(scan16)`/`invTxfm2dAddHb`, `getIntraUvTxType(c.uv, TX_16X16, 1)`, `getIntraUvFastRate` at BLOCK_16X16/16/16, luma 16x16 availability tables with the P3-8o clamp; 61 candidates, reference stable sort, 16+DC full loop; named deviation: pinned SVT hardcodes 4:2:0 at `enc_intra_prediction.c:442-443`/`product_coding_loop.c:7466-7734`, mapped to AV1-spec 4:4:4 geometry; CFL not searched on the HBD path, emitted UV row `cfl_allowed = 1` at 16x16 per `rd_cost.c:483`). Emitted UV mode/angle, `writeUvMode`/`writeUvAngleDelta(BLOCK_16X16)`, and TX_16X16 per-plane `writeBlockCoeffs` with `uvDir = uv2y(uvMode)` come from the choice; chroma recon is the search's reconstructed prediction; `uvModeAbove/Left` updated over the 4x4 chroma mi; no-txtTables DC fallback remains. 11 new P3-8t tests in `test_p4_10_hbd.cpp` plus the generalized `hbdChromaTarget444` oracle (db = lumaB 8/16) and `hbdLumaTileBump`: 10-bit V/H/PAETH copies, V angle -3, coded residual (4x4 +640 patch) under a non-DC mode, flat DC control under a cosine-bump luma, flat chroma under directional luma (leaf 9 luma V_PRED -> UV_V_PRED angle 0; measured rate 1,132 vs DC 1,459 and H 4,117 bits), 96x80 leaf 5 D45/D203 with full nTR/nBL = 16, 88x80 leaf 17 D45 with the partial nTR = 8 clamp, and a 12-bit V copy. RED `red_p3_8t_l6.log` (P3-8s pipeline + final tests) 11 cases 1 passed / 10 failed, 940 assertions 905 passed / 35 failed (old HBD 4:4:4 leaf-16 emitted UV mode 0: V 0 vs 1 eobs 121/121 diff 464; H 0 vs 2 eobs 21/21 diff 256; PAETH 0 vs 12 eobs 122/122 diff 488; angle 0 vs 1 and 0 vs -3 eobs 153/153 diff 485; coded residual mode 0 != DC; flat-under-V_PRED 0 vs 1; D45 96x80 0 vs 3 eobs 100/100 diff 487; D203 96x80 0 vs 7 eobs 34/34 diff 466; D45 88x80 0 vs 3 eobs 225/239 diff 501; 12-bit V 0 vs 1 eobs 121/121 diff 496); GREEN `green_p3_8t_l6.log` 11/11, 940 assertions; full l6 `green_p3_8t_l6_full.log` 698/698, 1,516,238 (was 687/687, 1,515,298); other suites l7 156, l8 68, l15 312, l16 458, l17 205, l19 84, l9 378, CLI 79 all pass. `probe_p3_8t.py` 101 cases plus 6 determinism re-checks, `cases=101 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8s CLI, new = P3-8t CLI; both libdav1d and libaom-av1 decode == recon on every old and new case): 30 changed HBD 4:4:4 streams (24 grids with 16x16 leaves across C444p10/C444p12, e.g. grid80x80_C444p10 9,246 -> 9,017 B, grid128x96_C444p10 17,685 -> 17,140 B; 6 HBD 16x16 targets target16V/H/PAETH_C444p10 6,181/4,400/4,438 -> 6,019/4,295/4,295 B and C444p12 6,207/4,422/4,464 -> 6,121/4,364/4,364 B); luma SSE unchanged in every case; 71 controls byte-identical; no committed artifact changed. Gates: Release CTest 25/25 in 323.73 s; Debug ASan CTest 25/25 in 2106.23 s; GATE unchanged (920,796 B / 442 lines, sha 6156095278..., diff 0); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 936 cases / 578.1 s and part 4 1,392 cases / 861.8 s, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 update (P3-8u): CFL chroma search now runs on the 8-bit 4:4:4 keyframe 8x8 and 16x16 lossy leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, rd_cost.c:483), the 4:4:4 analog of the P3-8l 8-bit 4:2:0 CFL leaves; the 4:4:4 64x64 leaf keeps cfl_allowed 0. `src/l6_pipeline/md_cfl.h` (+7) / `src/l6_pipeline/md_cfl.cpp` (+17 / -1): new `mdc::cflLuma444Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)` maps the reference 4:2:0 luma subsampling (`svt_cfl_luma_subsampling_420_lbd_c`, intra_prediction.c:421-431) to 4:4:4 geometry: no subsampling, every luma reconstruction sample enters the AC buffer at Q3 (`output_q3[i] = input[i] << 3`, rows at `kCflBufLine` stride, `input += input_stride`). `cflLumaSubsampling420Lbd`, `subtractAverage`, `cflPredictLbd`, the CflPlane evaluation and the CDF/alpha helpers are unchanged; `md_cfl.cpp` also gains the missing final newline. `src/l6_pipeline/pipeline.cpp` (+39 / -17): the CFL candidate block of `chooseKeyframeChroma420<DB>` is now `if constexpr (DB == 4 || DB == 8 || DB == 16)` and gates on `if (lumaRecon != nullptr)` (the `!chroma444` restriction is removed). AC select: `if (chroma444) mdc::cflLuma444Lbd(lumaRecon, lumaStride, acQ3, DB, DB); else mdc::cflLumaSubsampling420Lbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB);`; `const int log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4);`; `mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db);`. `evalCflPlane`'s transform chain gains the DB = 16 arm: `if constexpr (DB == 4)` 4x4 (`fwdTxfm2d4x4` / `quantizeFp4x4(cb, g.qt, g.lscan4, ...)` / `invTxfm2dAdd4x4`), `else if constexpr (DB == 8)` 8x8 (`fwdTxfm2d8x8` / `quantizeFp8x8(cb, g.qt, g.uscan8, ...)` / `invTxfm2dAdd8x8`), `else` 16x16 (`fwdTxfm2d16x16(res, cb, 16, tt)` / `quantizeFp16x16(cb, g.qt, g.lscan16, ev->qc, ev->dq, &ev->eob)` / `invTxfm2dAdd16x16(ev->dq, blk, 16, tt)`), all DCT_DCT. The CFL alpha search (reference `av1_cost_calc_cfl` / `md_cfl_rd_pick_alpha`), `cflPredictLbd` prediction, `checkBestIndependentCfl` selection (the independent winner keeps the leaf only when strictly cheaper; ties select CFL) and the alpha CDFs are the landed P3-8l machinery. `encodeKeyframeGridLeaf16`'s 4:4:4 call is now `chooseKeyframeChroma420<16>(g, px, py, uvRow, 16, hasTop, hasLeft, lumaRec, 16, true)` and `encodeKeyframeGridLeaf8`'s is `chooseKeyframeChroma420<8>(g, px, py, uvRow, 8, hasTop, hasLeft, lumaRec, 8, true)`. 4:4:4 emission: `encodeKeyframeGridLeaf16` now writes the CFL alphas as `entropy::writeCflAlphas(g.w, g.fc, chromaChosen ? chroma.cflAlphaIdx : chroma444Choice.cflAlphaIdx, chromaChosen ? chroma.cflAlphaSigns : chroma444Choice.cflAlphaSigns)` when `chosenUv == UV_CFL_PRED`; `encodeKeyframeGridLeaf8` writes them when `chosenUv == UV_CFL_PRED && (chromaChosen || chroma444Chosen)` from `chroma` if `chromaChosen` else `chroma444Choice`. The UV mode symbol already uses `cfl_allowed = 1` for the 8x8/16x16 4:4:4 leaves, the coefficient direction is `uv2y(UV_CFL_PRED) = DC_PRED` (intra.cpp:20-25) with the chosen DCT_DCT tx type, and the chroma reconstruction is the search's reconstructed CFL prediction. The 64x64 4:4:4 leaf still emits `cfl_allowed = 0` and never reaches the CFL block (DB = 32). Named deviation: the pinned SVT reference hardcodes 4:2:0 chroma in its CFL AC derivation (`svt_cfl_luma_subsampling_420_lbd_c`, intra_prediction.c:421-431) and its CFL search (product_coding_loop.c:7466-7734, enc_intra_prediction.c:442-443), so the 4:4:4 CFL AC is a mapped extension: full-resolution luma reconstruction at Q3 with the same average subtraction (`(DB*DB)>>1`, `2*log2db`), not a verbatim SVT 4:4:4 code path; CFL remains unsearched on the HBD path (no HBD CFL kernels; the HBD UV row keeps `cfl_allowed = 1` as a symbol-only allowance). `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+264 / -4): new `CflTarget444` struct and `cflTarget444(W, H, px, py, alphaU, alphaV, yOverride, cornerDelta, patchW, patchH, expectB)` inside the anonymous namespace (before `}  // namespace`): the 4:4:4 target chroma region is the flat-128 base (DC predictor 128) plus `clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6))`, where `ac = (lumaRecon << 3)` minus the block average with `round_offset (DB*DB)>>1`, `num_pel_log2 2*log2(DB)`, `DB = lumaB` (8/16/64). Six new P3-8u cases at the end of the file: (1) 16x16 CFL searched alphas on 80x80 leaf 9 (`cflLumaTile420(W,H,64,64,16)`, alpha U +4 / V -3: `t.signs == 6`, `t.idx == 0x32`, decoded `uvModes[9] == UV_CFL_PRED`, `uvAngles[9] == 0`, `cflSigns[9] == 6`, `cflIdx[9] == 0x32`, eobs U/V 0, 16x16 recon U/V diff 0); (2) 16x16 zero-sign U plane (alpha U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, recon U all 128 and V diff 0); (3) 8x8 CFL on 72x72 leaf 17 with alpha U +3 / V +2 (`signs == 7`, `idx == 0x21`, eobs 0/0, recon diff 0); (4) 16x16 coded residual under CFL (`cornerDelta 40` on the top-left 8x8 patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[9] > 0`, `eobsV[9] > 0`; DCT_DCT); (5) flat 4:4:4 chroma with the cosine-bump luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) 4:4:4 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`). `readBack`'s 4:4:4 64 branch now accumulates `chromaEnergy` from `lastEob` (the never-CFL fixture runs `readBack` with `requireChromaEnergy = true`); two stale preambles (P3-8q and P3-8s saying CFL is not searched on 4:4:4) are updated. RED (`red_p3_8u_l6.log`, unmodified P3-8t pipeline + final 6-test file): 6 cases, 1 passed / 5 failed, 743 assertions, 722 passed / 21 failed. The 1 pass is the flat-chroma control (the old DC-only 4:4:4 leaves already emit UV_DC_PRED there). Failures on the old code (4:4:4 leaves emitted UV mode 0 and no CFL alphas): 16x16 CFL `uvModes[9]` 0 vs 13, cflSigns -1 vs 6, cflIdx -1 vs 0x32, eobs U/V 5/5 vs 0/0, recon diff 114; zero-sign U 0 vs 13, -1 vs 1, -1 vs 3, eobsV 5 vs 0, diff 54; 8x8 CFL 0 vs 13, -1 vs 7, -1 vs 0x21, eobs 5/5 vs 0/0, diff 64; coded residual mode 0 vs 13, cflSigns -1, cflIdx -1; 64x64 never-CFL failed only `c.chromaEnergy > 0` (0 > 0) before the read-back energy fix. GREEN (`green_p3_8u_l6.log`, P3-8u focus): 6 cases / 743 assertions. Full l6 (`green_p3_8u_l6_full.log`): 704/704 cases, 1,516,981 assertions (was 698/698, 1,516,238); the existing P3-8q/P3-8s independent-search tests still pass (CFL did not steal those winners). Other suites (`suites_after_p3_8u.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8u.py` 71 cases plus 8 determinism re-checks, `cases=71 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8t CLI `av1_gpu_cli_p3_8t.exe`, new = P3-8u CLI `av1_gpu_cli_p3_8u.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True on every row): 16 changed 8-bit 4:4:4 streams: grid80x80_C444 8,932 -> 8,930 B, grid96x80_C444 10,436 -> 10,439 B, grid72x80_C444 7,969 -> 7,976 B, grid88x80_C444 9,359 -> 9,359 B (same size, different bytes), grid80x96_C444 10,461 -> 10,459 B, grid96x96_C444 12,059 -> 12,060 B, grid88x72_C444 8,319 -> 8,320 B, grid72x88_C444 8,379 -> 8,385 B, grid96x72_C444 9,442 -> 9,440 B, grid88x88_C444 9,774 -> 9,773 B, grid104x88_C444 13,275 -> 13,274 B, grid72x72_C444 7,182 -> 7,183 B, grid104x72_C444 11,801 -> 11,800 B, grid72x104_C444 12,561 -> 12,565 B, target16H_C444 4,250 -> 4,248 B and target16PAETH_C444 4,255 -> 4,248 B; luma SSE unchanged in every case (only chroma recon changed); 55 controls byte-identical (target16V_C444 and 7 C444 grids where CFL does not win or is not allowed: ctrl_grid128x128_C444, ctrl_grid64x64_C444, ctrl_grid64x128_C444, ctrl_grid128x64_C444, ctrl_grid192x128_C444, ctrl_grid104x104_C444, ctrl_grid128x96_C444; all 8-bit 4:2:0/4:2:2/monochrome grids; all HBD C444p10/C444p12 grids in the control set; HBD C420p10/C422p10/Cmono10/C420p12/C422p12 grids; 8-bit and HBD lossless; P3-8r HBD 8x8 targets ctrl_target8V/H/PAETH_C444p10). Determinism bytes: grid80x80_C444 8,930; grid72x72_C444 7,183; grid88x72_C444 8,320; grid96x80_C444 10,439; grid128x96_C444 17,004; target16V_C444 5,970; grid80x80_C444p10 9,017; grid80x80_C444p12 9,213. No committed artifact changed. Gates: Release CTest 25/25 in 321.59 s (`ctest_release_p3_8u.log`); Debug ASan CTest 25/25 in 2129.26 s (`ctest_asan_p3_8u.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8u.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8u.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8u.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8u.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8u.log`; doc unchanged); proof part 3 936 cases / 580.9 s (`size3_run_p3_8u.log`; per-run logs `size3_*_p3_8u.log`), part 4 1,392 cases / 865.8 s (`size4_run_p3_8u.log`; per-run logs `size4_*_p3_8u.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8u.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8u.log`).

2027-01-02 update (P3-8v): CFL chroma search now runs on the HBD (10/12-bit) 4:2:0 keyframe 8x8 and 16x16 lossy leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, rd_cost.c:483), the HBD analog of the P3-8l 8-bit 4:2:0 CFL leaves; the HBD 64x64 leaf keeps cfl_allowed 0. `src/l6_pipeline/md_cfl.h` (+10) / `src/l6_pipeline/md_cfl.cpp` (+30): HBD twins of the reference CFL kernels. `mdc::cflPredictHbd(const std::int16_t* pred_buf_q3, std::uint16_t* pred, std::int32_t pred_stride, std::uint16_t* dst, std::int32_t dst_stride, std::int32_t alpha_q3, std::int32_t bit_depth, std::int32_t width, std::int32_t height)` mirrors `svt_cfl_predict_hbd_c` (C_DEFAULT/cfl_c.c:45-58) over `get_scaled_luma_q0` (:16-20), adding the prediction to the base and clipping at the live bit depth (`clipPixelHighbd`, 10 or 12). `mdc::cflLumaSubsampling420Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)` mirrors `svt_cfl_luma_subsampling_420_hbd_c` (intra_prediction.c:437-445): each 2x2 luma sum enters at Q3 (`(a+b+c+d) << 1`) with rows at `kCflBufLine`. `getScaledLumaQ0`, `clipPixelHighbd`, `subtractAverage`, `cflIdxToAlpha` and the alpha CDF helpers are reused unchanged. `src/l6_pipeline/pipeline.cpp` (+356 / -30): new `struct CflHbdResult` and `template <int DB> void cflSearchHbd420(...)` shared by the HBD keyframe 16x16 (DB = 8, TX_8X8) and 8x8 (DB = 4, TX_4X4) 4:2:0 lossy leaves. AC: `mdc::cflLumaSubsampling420Hbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB)` then `mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db)` with `log2db = (DB == 4) ? 2 : 3` (mirrors compute_cfl_ac_components, product_coding_loop.c:3656-3661). `evalCflPlane(comp, alphaQ3, ...)` predicts over the DC base with `mdc::cflPredictHbd`, takes the residual, runs DCT_DCT (`fwdTxfm2d4x4N2` for DB = 4, `highbdFwdTxfmHb` for DB = 8), `quantizeFpHb`, `invTxfm2dAddHb`, SSE and `txbEstimateCoeffBits` with `txSizeInt` TX_4X4/TX_8X8 and `kComponentChromaCb`/`kComponentChromaCr` (mirrors the HBD arms of av1_cost_calc_cfl, :3375-3385 and :3449-3459). Alpha search mirrors `md_cfl_rd_pick_alpha` (:3500-3631): zero-alpha initialization over both joint signs of the other plane (PLANE_SIGN_TO_JOINT_SIGN :3494), alphabet c = 0..15 with alpha = +-(c + 1), `kCflItrTh = 2`, `me.cflAlphaFacBits` and the `me.intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]` mode cost; the final per-plane CFL full loop prices with `l16_rdo::getIntraUvFastRate(..., uvRateBs, uvRatePx, uvRatePx, px, py, true, 0, 0)` and `RDCOST(lam, cflBits + uvRateCfl, cflDist << 4)`. `chooseKeyframeChroma420Hb<DB>` gains trailing `lumaRecon = nullptr, lumaStride = 0`; its new `if constexpr (DB == 8)` CFL block runs only when `lumaRecon != nullptr && !chroma444`, builds the DC base with `predict(cands[0], dcPred)` and calls `cflSearchHbd420<DB>` with `BLOCK_16X16`/16; the independent winner keeps the leaf only when strictly cheaper (ties select CFL, check_best_indepedant_cfl :3850-3958). `chooseKeyframeChroma420Hb4` gains trailing `lumaRecon = nullptr, lumaStride = 0, lumaB = 0` and runs `cflSearchHbd420<4>` (`BLOCK_8X8`/8) only when `lumaRecon != nullptr`. `KeyframeChromaChoiceHb` and `KeyframeChromaChoiceHb4` gain `cflAlphaIdx` and `cflAlphaSigns`. In `encodeFrameKeyframeGridHbd10Q` the 16x16 and 8x8 leaf luma reconstructions (`invTxfm2dAddHb` over `choice.pred`, written to `reconY`) moved before the chroma search so the CFL candidate can read them; the 4:2:0 calls pass `lumaRec, 16` / `lumaRec, 8, 8`, the 4:4:4 calls keep the defaults (no mapped HBD 4:4:4 CFL). Emission: the UV mode symbol already uses `cfl_allowed = 1` for the 8x8/16x16 4:2:0 leaves (`rd_cost.c:483`); both HBD leaves now write the searched CFL alphas (`entropy::writeCflAlphas`) immediately after the UV mode symbol whenever the decoded UV mode is `UV_CFL_PRED`, before `writeUvAngleDelta`. The coefficient direction is `uv2y(UV_CFL_PRED) = DC_PRED`, the CFL tx type is DCT_DCT (`product_coding_loop.c:3750`), and the chroma reconstruction is the search's reconstructed CFL prediction. The 8-bit paths, the HBD 4:4:4/4:2:2/monochrome leaves and the HBD 64x64 leaves are unchanged. Named deviation / mapping note: the HBD 4:2:0 CFL is the reference geometry, not a 4:4:4-style mapped extension: AC is the reference 4:2:0 HBD subsampling (`intra_prediction.c:437-445`), prediction is `svt_cfl_predict_hbd_c` at the live bit depth, and the R-D search mirrors the `SVT_EFFECTIVE_HBD_MD` arms of av1_cost_calc_cfl / md_cfl_rd_pick_alpha (`product_coding_loop.c:3327-3631`). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL stays unsearched on the HBD 4:4:4/4:2:2 leaves (the mapped HBD 4:4:4 AC extension is deliberately not added in this slice) and on lossless leaves. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+298 / -1): new `CflTarget420Hbd` struct, `cflRoundPow2Signed` and `cflTarget420Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta, patchW, patchH)` in the anonymous namespace before `}  // namespace`: flat mid-grey chroma base (`1 << (bd - 1)`), a first `hbdLumaTileBump` walk establishes the target leaf's luma reconstruction, AC via the reference HBD 4:2:0 subsampling + average subtraction, target `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, signs/index per `cfl_idx_to_alpha` / `CFL_SIGN_U/V`, optional `cornerDelta` patch (10-bit units, shifted by `bd - 10`). Seven new P3-8v cases at the end of the file: (1) 10-bit 16x16 CFL on 128x96 leaf 17 (U +4 / V -3: `signs == 6`, `idx == 0x32`, decoded `uvModes[17] == UV_CFL_PRED`, `uvAngles[17] == 0`, `cflSigns[17] == 6`, `cflIdx[17] == 0x32`, eobs 0/0, 64 chroma recon samples per plane diff 0); (2) 10-bit 16x16 zero-sign U plane (U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, U recon flat 512, V diff 0); (3) 10-bit 8x8 CFL on 72x72 leaf 17 (U +3 / V +2: `signs == 7`, `idx == 0x21`, eobs 0/0, 16 chroma samples per plane diff 0); (4) 10-bit 16x16 coded residual under CFL (`cornerDelta 160` on a 4x4 chroma patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[17] > 0`, `eobsV[17] > 0`); (5) flat chroma with luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) HBD 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`); (7) 12-bit 16x16 CFL with alphas +4/-3 (`signs == 6`, `idx == 0x32`, eobs 0/0, 64 chroma samples per plane diff 0). Fix-forward: the P3-8m `UV_H_PRED` horizontal-copy test now builds its base with constant 200 on the left and vertical 20/1000 stripes above (via `fillChroma420Hbd`), because the default-gradient base now makes the left neighbour (leaf 16) choose CFL and leaves a sloped left column; the port's chroma coefficient-bit estimate uses the fixed zero txb-skip context (pre-existing named limit), which can rank a one-coefficient H_PRED angle delta below the all-zero angle 0 when the column has slope; the striped base keeps the horizontal copy the unique zero-residual predictor and every H angle delta ties at eob 0 (angle 0 then wins on the angle-delta rate). The other P3-8m tests are unchanged. RED (`red_p3_8v_l6.log`, unmodified P3-8u pipeline + final 7-test file): 7 cases, 2 passed / 5 failed, 820 assertions, 476 passed / 344 failed. The 2 passes are the flat-chroma control (the old HBD leaves already emit UV_DC_PRED there) and the 64x64 never-CFL control. Failures on the old code (the HBD leaves emitted UV mode 0 and no CFL alphas): 10-bit 16x16 CFL 121 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobsU`/`eobsV` 5/5 vs 0/0, 56 U + 60 V recon mismatches); zero-sign U 60 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 3, `eobsV` 5 vs 0, 56 V recon mismatches, U recon already 512); 10-bit 8x8 CFL 27 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21 (33), `eobs` 5/5 vs 0/0, 12 U + 10 V recon mismatches); coded residual 3 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 >= 0, `cflIdx` -1 >= 0; eobs U/V > 0 already held under the old independent winner); 12-bit 16x16 CFL 133 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobs` 5/5 vs 0/0, 64 U + 64 V recon mismatches). GREEN (`green_p3_8v_l6.log`, P3-8v focus: 7 cases / 820 assertions; `green_p3_8v_p3_8m_l6.log`, P3-8m focus: 7 cases / 707 assertions). Full l6 (`green_p3_8v_l6_full.log`): 711/711 cases, 1,517,801 assertions (was 704/704, 1,516,981 at P3-8u), 48.1 s. Other suites (`suites_after_p3_8v.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8v.py` 94 cases plus 8 determinism re-checks, `cases=94 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8u CLI `av1_gpu_cli_p3_8u.exe`, new = P3-8v CLI `av1_gpu_cli_p3_8v.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 40 changed streams = 34 HBD 4:2:0 grid streams (10-bit 15: grid80x80 3,153 -> 3,153 B, grid72x72 2,575 -> 2,578 B, grid72x88 3,072 -> 3,072 B, grid128x96 5,995 -> 5,990 B, grid96x80 3,524 -> 3,524 B, grid80x96 3,672 -> 3,672 B, grid96x96 4,108 -> 4,109 B, grid72x104 4,396 -> 4,398 B, grid104x88 3,984 -> 3,983 B, grid88x88 3,365 -> 3,365 B, grid88x80 3,258 -> 3,258 B, grid72x80 2,968 -> 2,970 B, grid72x96 3,488 -> 3,489 B, grid88x96 3,787 -> 3,788 B, grid96x88 3,656 -> 3,656 B; 12-bit 19: grid80x80 3,263 -> 3,262 B, grid72x72 2,686 -> 2,701 B, grid88x72 2,965 -> 2,985 B, grid72x88 3,219 -> 3,219 B, grid128x96 6,294 -> 6,298 B, grid96x80 3,624 -> 3,631 B, grid80x96 3,817 -> 3,808 B, grid96x96 4,258 -> 4,261 B, grid104x72 3,506 -> 3,518 B, grid72x104 4,521 -> 4,493 B, grid104x88 4,114 -> 4,118 B, grid88x88 3,494 -> 3,505 B, grid88x80 3,390 -> 3,400 B, grid72x80 3,122 -> 3,121 B, grid80x72 2,856 -> 2,865 B, grid72x96 3,691 -> 3,686 B, grid96x72 3,227 -> 3,244 B, grid88x96 3,953 -> 3,958 B, grid96x88 3,754 -> 3,761 B) plus the 6 explicit HBD CFL targets (target16_10_43 747 -> 742 B, target16_10_zeroU 745 -> 743 B, target8_10_32 556 -> 553 B, target16_10_coded 767 -> 767 B, target16_12_43 779 -> 774 B, target8_12_32 608 -> 604 B; every target recon changed, luma SSE unchanged); 54 controls byte-identical: HBD 4:2:0 grids made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192 at 10 and 12 bit), 6 HBD 4:2:0 grids where the searched CFL candidate loses on every leaf (10-bit 88x72, 104x72, 104x104, 80x72, 96x72; 12-bit 104x104), all 8-bit streams (4:2:0/4:4:4/4:2:2/mono), HBD 4:4:4/4:2:2/monochrome grids, and 8-bit and HBD lossless. Determinism bytes: grid80x80_C420p10 3,153; grid72x72_C420p10 2,578; grid128x96_C420p10 5,990; grid80x80_C420p12 3,262; target16_10_43 742; target8_10_32 553; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444 8,930. No committed artifact changed. Gates: Release CTest 25/25 in 325.69 s (`ctest_release_p3_8v.log`); Debug ASan CTest 25/25 in 2179.95 s (`ctest_asan_p3_8v.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8v.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8v.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8v.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8v.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8v.log`; doc unchanged); proof part 3 936 cases / 580.1 s (`size3_run_p3_8v.log`; per-run logs `size3_*_p3_8v.log`), part 4 1,392 cases / 882.0 s (`size4_run_p3_8v.log`; per-run logs `size4_*_p3_8v.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8v.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8v.log`).

2027-01-02 update (P3-8w): CFL chroma search now runs on the HBD (10/12-bit) 4:4:4 keyframe 8x8 and 16x16 lossy leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, rd_cost.c:483), the HBD analog of the P3-8u mapped 8-bit 4:4:4 CFL leaves; the HBD 4:4:4 64x64 leaf keeps cfl_allowed 0. `src/l6_pipeline/md_cfl.h` (+7) / `src/l6_pipeline/md_cfl.cpp` (+15): `mdc::cflLuma444Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)`, the HBD twin of the P3-8u mapped `cflLuma444Lbd`: every uint16 luma reconstruction sample enters the AC buffer at Q3 (`input[i] << 3`, no subsampling; 4095 << 3 = 32760 fits int16) with rows at `kCflBufLine`; `subtractAverage` then removes the block average. `cflPredictHbd`, `cflLumaSubsampling420Hbd`, `getScaledLumaQ0`, `clipPixelHighbd`, `subtractAverage`, `cflIdxToAlpha` and the alpha CDF helpers are reused unchanged. `src/l6_pipeline/pipeline.cpp` (+72 / -48): `cflSearchHbd420<DB>` is renamed `cflSearchHbd<DB>` and takes a trailing `bool chroma444` before the result pointer. AC: `chroma444` selects `mdc::cflLuma444Hbd(lumaRecon, lumaStride, acQ3, DB, DB)` (the mapped full-resolution uint16 luma at Q3) and otherwise keeps `mdc::cflLumaSubsampling420Hbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB)`; `subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db)` with `log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4)` (DB = 16 uses num_pel_log2 8). The forward/inverse tx sizes generalize to TX_4X4 (DB = 4, `fwdTxfm2d4x4N2`), TX_8X8 (DB = 8) and TX_16X16 (DB = 16), both through `highbdFwdTxfmHb` for DB > 4, and `txbEstimateCoeffBits` uses the matching `txSizeInt`/`txSizeUv`; `CflHbdResult` arrays grow from 64 to 256 entries so the DB = 16 copy of `qc`/`dq`/`pred` fits. `chooseKeyframeChroma420Hb<DB>` now runs the CFL block for `DB == 8 || DB == 16` whenever `lumaRecon != nullptr` (dropping the `!chroma444` gate): the independent winner keeps the leaf only when strictly cheaper (ties select CFL, check_best_indepedant_cfl :3850-3958). The `getIntraUvFastRate` block size is `BLOCK_16X16`/16 when `DB == 16 || !chroma444` and `BLOCK_8X8`/8 for the 4:4:4 8x8 leaf. In `encodeFrameKeyframeGridHbd10Q` the 4:4:4 8x8/16x16 call sites now pass the leaf's `lumaRec` (stride 8/16) instead of the defaults; the 4:2:0 calls are unchanged apart from the rename. The already generic emission writes `entropy::writeCflAlphas` for the 4:4:4 choice where `chosenUv == UV_CFL_PRED` and reconstructs from the search's `qc`/`pred` with DCT_DCT. Emission: the 4:4:4 leaf UV mode symbol already uses `cfl_allowed = 1` (`rd_cost.c:483`); the 16x16 and 8x8 leaf writers already emitted `entropy::writeCflAlphas` after `writeUvMode` whenever the chosen UV mode is `UV_CFL_PRED` (generic `chromaChosen || chroma444Chosen` branch, used since P3-8v), before `writeUvAngleDelta`, and the 4:4:4 reconstruction path emits each plane's coefficients with `uv2y(UV_CFL_PRED) = DC_PRED`, DCT_DCT and the search's reconstructed prediction. The 4:2:0 HBD path, all 8-bit paths, HBD 4:2:2/monochrome leaves and the HBD 4:4:4 64x64 leaves are byte-identical. Named deviation / mapping note: the reference hardcodes 4:2:0 luma subsampling (`intra_prediction.c:421-431` 8-bit, `:437-445` HBD), so the HBD 4:4:4 AC input is a mapped extension exactly parallel to the P3-8u 8-bit mapping: every full-resolution uint16 luma sample enters at Q3 (`luma << 3`, fitting int16 for 10 and 12 bit) and `subtractAverage` removes the block average with `num_pel_log2 = 2 * log2(db)` (db 8 -> 6, 16 -> 8); prediction is the reference `svt_cfl_predict_hbd_c` at the live bit depth (`cfl_c.c:45-58`), the alpha search is `md_cfl_rd_pick_alpha` (`product_coding_loop.c:3500-3631`), and the comparison with the independent winner is `check_best_indepedant_cfl` (:3850-3958). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL stays unsearched on the HBD 4:2:2 leaves, the HBD 4:4:4 64x64 leaf (`cfl_allowed = 0`) and lossless leaves. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+264): new `CflTarget444Hbd` struct and `cflTarget444Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta, patchW, patchH)` in the anonymous namespace beside `cflTarget420Hbd`: flat mid-grey 4:4:4 chroma base (`1 << (bd - 1)`), a first `hbdLumaTileBump` walk establishes the target leaf's luma reconstruction, AC as `uint16 luma << 3` with average subtraction `num_pel_log2 = 2 * log2(db)` (8 -> 6, 16 -> 8, 64 -> 12), target `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, signs/index per `cfl_idx_to_alpha` / `CFL_SIGN_U/V`, optional `cornerDelta` patch (10-bit units, shifted by `bd - 10`). Seven new P3-8w cases at the end of the file: (1) 10-bit 4:4:4 16x16 CFL on 80x80 leaf 9 (U +4 / V -3: `signs == 6`, `idx == 0x32`, decoded `uvModes[9] == UV_CFL_PRED`, `uvAngles[9] == 0`, `cflSigns[9] == 6`, `cflIdx[9] == 0x32`, eobs 0/0, 256 chroma recon samples per plane diff 0); (2) 10-bit 16x16 zero-sign U plane (U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, U recon flat 512, V diff 0); (3) 10-bit 4:4:4 8x8 CFL on 72x72 leaf 17 (U +3 / V +2: `signs == 7`, `idx == 0x21`, eobs 0/0, 64 chroma samples per plane diff 0); (4) 10-bit 16x16 coded residual under CFL (`cornerDelta 160` on a 4x4 chroma patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[9] > 0`, `eobsV[9] > 0`); (5) flat 4:4:4 chroma with luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) HBD 4:4:4 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`); (7) 12-bit 4:4:4 16x16 CFL with alphas U +3 / V -3 (`signs == 6`, `idx == 0x22`, eobs 0/0, 256 chroma samples per plane diff 0). Fix-forward: the first 12-bit draft used U +4 / V -3 and failed after the implementation because `md_cfl_rd_pick_alpha`'s reference early exit (`c > itr_th (2) && progress < c`, `product_coding_loop.c:3566-3568`) can stop before U `c = 3` on the 12-bit 16x16 block, selecting U alpha 0 / V alpha 3 (`cflIdx` 0x02) with a coded U residual; the 12-bit fixture now uses alphas inside `itr_th` reach and a comment records that reference search behavior. The 10-bit 16x16 case still reaches `c = 3` and pins U +4. No existing P3-8r/P3-8t/P3-8v test was changed. RED (`red_p3_8w_l6.log`, unmodified P3-8v pipeline + final 7-test file): 7 cases, 2 passed / 5 failed, 2,003 assertions, 962 passed / 1,041 failed. The 2 passes are the flat-chroma control (the old HBD 4:4:4 leaves already emit UV_DC_PRED there) and the 64x64 never-CFL control. Failures on the old code (the HBD 4:4:4 leaves emitted UV mode 0 and no CFL alphas): 10-bit 16x16 CFL 292 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobsU`/`eobsV` 5/5 vs 0/0, 196 U + 91 V recon mismatches); zero-sign U 200 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 3, `eobsV` 5 vs 0, 196 V recon mismatches, U recon already 512); 10-bit 8x8 CFL 101 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21 (33), `eobs` 5/5 vs 0/0, 52 U + 44 V recon mismatches); coded residual 3 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 >= 0, `cflIdx` -1 >= 0; eobs U/V > 0 already held under the old independent winner); 12-bit 16x16 CFL 445 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobs` 5/5 vs 0/0, 246 U + 194 V recon mismatches). GREEN (`green_p3_8w_l6.log`, P3-8w focus: 7 cases / 2,003 assertions; `green_p3_8w_rtv_l6.log`, P3-8r/P3-8t/P3-8v focus: 27 cases / 2,974 assertions). Full l6 (`green_p3_8w_l6_full.log`): 718/718 cases, 1,519,804 assertions (was 711/711, 1,517,801 at P3-8v), 48.3 s. Other suites (`suites_after_p3_8w.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8w.py` 125 cases plus 8 determinism re-checks, `cases=125 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8v CLI `av1_gpu_cli_p3_8v.exe`, new = P3-8w CLI `av1_gpu_cli_p3_8w.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 60 changed streams = 54 HBD 4:4:4 grid streams (10-bit 27: grid80x80 9,017 -> 9,018 B, grid96x80 10,558 -> 10,561 B, grid72x80 8,049 -> 8,048 B, grid88x80 9,476 -> 9,471 B, grid80x96 10,539 -> 10,538 B, grid96x96 12,163 -> 12,166 B, grid88x72 8,423 -> 8,416 B, grid72x88 8,441 -> 8,439 B, grid96x72 9,554 -> 9,552 B, grid88x88 9,869 -> 9,860 B, grid104x88 13,374 -> 13,378 B, grid72x72 7,256 -> 7,255 B, grid104x72 11,920 -> 11,919 B, grid72x104 12,694 -> 12,697 B, grid128x96 17,140 -> 17,144 B, grid80x72 7,993 -> 7,991 B, grid96x88 10,982 -> 10,985 B, grid88x96 11,017 -> 11,009 B, grid72x96 9,405 -> 9,408 B, grid104x80 12,937 -> 12,947 B, grid80x88 9,416 -> 9,413 B, grid88x104 14,411 -> 14,394 B, grid72x112 13,211 -> 13,212 B, grid112x72 12,064 -> 12,063 B, grid80x104 13,850 -> 13,844 B, grid112x80 13,412 -> 13,416 B, grid80x112 14,588 -> 14,584 B; 12-bit 27: grid80x80 9,213 -> 9,303 B, grid96x80 10,838 -> 10,910 B, grid72x80 8,297 -> 8,358 B, grid88x80 9,753 -> 9,884 B, grid80x96 10,847 -> 10,886 B, grid96x96 12,572 -> 12,622 B, grid88x72 8,584 -> 8,733 B, grid72x88 8,725 -> 8,773 B, grid96x72 9,742 -> 9,814 B, grid88x88 10,200 -> 10,295 B, grid104x88 13,716 -> 13,736 B, grid72x72 7,419 -> 7,445 B, grid104x72 12,019 -> 12,043 B, grid72x104 12,826 -> 12,872 B, grid128x96 17,661 -> 17,649 B, grid80x72 8,134 -> 8,202 B, grid96x88 11,319 -> 11,382 B, grid88x96 11,406 -> 11,506 B, grid72x96 9,806 -> 9,845 B, grid104x80 13,225 -> 13,246 B, grid80x88 9,674 -> 9,743 B, grid88x104 14,582 -> 14,678 B, grid72x112 13,344 -> 13,381 B, grid112x72 12,267 -> 12,301 B, grid80x104 13,992 -> 14,000 B, grid112x80 13,765 -> 13,802 B, grid80x112 14,713 -> 14,767 B) plus 6 explicit mapped HBD 4:4:4 CFL targets (target444_16_10_43 749 -> 741 B, target444_16_10_zeroU 745 -> 742 B, target444_8_10_32 556 -> 552 B, target444_16_10_coded 791 -> 790 B, target444_16_12_33 781 -> 774 B, target444_8_12_32 609 -> 604 B; every target recon changed, luma SSE unchanged); 65 controls byte-identical: HBD 4:4:4 grids made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128 and the 104x104 layout at 10 and 12 bit), 30 HBD 4:2:0 grid streams (15 at 10-bit and 15 at 12-bit; the HBD 4:2:0 path is unchanged by P3-8w), 8-bit 4:4:4/4:2:0/4:2:2/monochrome grids, HBD 4:2:2/monochrome grids, and HBD and 8-bit lossless. Determinism bytes: grid80x80_C444p10 9,018; grid72x72_C444p10 7,255; grid128x96_C444p10 17,144; grid80x80_C444p12 9,303; target444_16_10_43 741; target444_8_10_32 552; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444 8,930. No committed artifact changed. Gates: Release CTest 25/25 in 327.11 s (`ctest_release_p3_8w.log`); Debug ASan CTest 25/25 in 2160.04 s (`ctest_asan_p3_8w.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8w.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8w.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8w.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8w.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8w.log`; doc unchanged); proof part 3 936 cases / 584.2 s (`size3_run_p3_8w.log`; per-run logs `size3_*_p3_8w.log`), part 4 1,392 cases / 858.3 s (`size4_run_p3_8w.log`; per-run logs `size4_*_p3_8w.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8w.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8w.log`).

2027-01-02 update (P3-8x): the independent chroma UV mode search now runs on the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves (4x8 / 8x16 chroma blocks at half-width/full-height coordinates, TX_4X8 / TX_8X16, mapped luma 8x8/16x16 availability); the 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback and CFL stays unsearched on 4:2:2. `src/l6_pipeline/pipeline.cpp` (+366 / -6): new `KeyframeChromaChoiceRectT<CW, CH>` struct beside `KeyframeChromaChoiceT<DB>` carrying `uvMode`, `angle`, `txType`, `eobU`/`eobV`, `qcU`/`dqU`/`qcV`/`dqV` and `predU`/`predV` with `CW * CH` entries (128 for the 16x16 leaf's 8x16 chroma block, 32 for the 8x8 leaf's 4x8 block). New `chooseKeyframeChroma422<CW, CH, LB>(g, px, py, lumaRow, hasTop, hasLeft)` after `chooseKeyframeChroma420`: the chroma block sits at half-width/full-height coordinates (`uvX = px / 2`, `uvY = py`), `CW`/`CH` = 8/16 at `LB = 16` and 4/8 at `LB = 8`; `haveTR`/`haveBL` come from `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` at the luma `px, py, LB` and the counts are clamped to the chroma block and frame edge (`nTR = min(CW, g.cw - (uvX + CW))`, `nBL = min(CH, g.ch - (uvY + CH))`, `nTop = CW`, `nLeft = CH`; mapped luma 8x8/16x16 availability). The neighbour UV modes come from `g.uvModeAbove[uvmiCol]` / `g.uvModeLeft[uvmiRow]` through `intra::uv2y`. The candidate set and search mirror the 4:2:0 search: 61 candidates (13 UV modes `UV_DC_PRED`..`UV_PAETH_PRED`, 7 angle deltas `-3`..`+3` for the eight directional `UV_V_PRED`..`UV_D67_PRED`), fast loop `analysis::variance8x16` (LB = 16) or `analysis::variance4x8` (LB = 8) summed over Cb and Cr plus the reference stable selection sort, a 16-candidate full loop with `UV_DC_PRED` always tested, `intra::buildIntraPredictorsUv` at `CW x CH`, `l16_rdo::getIntraUvTxType(uv, txSizeInt, 1)`, `fwdTxfm2d8x16`/`quantizeFp8x16`/`invTxfm2dAdd8x16` with `g.uscan8x16` (TX_8X16) or `fwdTxfm2d4x8`/`quantizeFp4x8`/`invTxfm2dAdd4x8` with `g.uscan4x8` (TX_4X8), `txbEstimateCoeffBits` (`txSizeInt` = `txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = the UV-derived tx type, `kComponentChroma`), `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, false, 0, 0)` and cost `RDCOST(g.txtLambda, tout.cb + tout.cr + uvRate, sse << 4)` with strict `<` (ties keep the earlier candidate). Wiring: `encodeKeyframeGridLeaf16` and `encodeKeyframeGridLeaf8` run the mapped search after the 4:4:4 block and before the 4:2:0 block when `!g.monochrome && g.chroma422 && g.txtTables != nullptr` into `KeyframeChromaChoiceRectT<8, 16>` / `<4, 8>`, with `lumaRow` = `fimodeToIntraMode[choice.filterIntra]` for filter-intra and `choice.mode` otherwise. The chosen UV mode and angle feed `writeUvMode` and `writeUvAngleDelta` (the condition gains `chroma422Chosen`; CFL alphas stay limited to the 4:2:0/4:4:4 CFL paths). The chosen 4:2:2 path updates `g.uvModeAbove`/`g.uvModeLeft` for the chroma mi units (2x4 for the 8x16 block, 1x2 for the 4x8 block), stores `coeffs[idx * 2048 + i]` (i < 128 or i < 32) and the eob, emits `writeBlockCoeffs(..., g.uscan8x16, TX_8X16, BLOCK_8X16, ...)` or `(..., g.uscan4x8, TX_4X8, BLOCK_4X8, ...)` with `COMPONENT_CHROMA`, `uv2y(uvMode)` and the choice's tx type, reconstructs 8x16/4x8 chroma from `predU`/`predV`, and returns; the old 4:2:2 DC fallback loops remain the `else` path. Emission: the 4:2:2 leaf UV mode and angle use the existing `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (BLOCK_16X16 / BLOCK_8X8) symbols with the chosen independent mode and angle; the chroma coefficient writer uses the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` path and the UV-derived tx type. The 4:2:2 64x64 leaf fallback (`UV_DC_PRED`, two TX_32X32 TUs per plane), all 4:2:0 and 4:4:4 leaves, HBD 4:2:2/4:4:4/4:2:0/monochrome leaves, lossless and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference hardcodes 4:2:0 chroma subsampling in its intra chroma predictor and independent-mode search (`enc_intra_prediction.c:442-443` ss_x = ss_y = 1, `product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:2:2 geometry (ss_x = 1, ss_y = 0), not a verbatim SVT 4:2:2 path. The mapped chroma availability is the luma 8x8/16x16 `have_tr`/`have_bl` decision because `svt_aom_intra_has_top_right` and `svt_aom_intra_has_bottom_left` keep the same plane_bw/bh ratios at 4:2:2 (`intra_prediction.c:705-761`, `:967-1035`), with counts clamped to the chroma block size and frame edge (`reconintra.c:1739-1754`, `:1804-1820`). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL is not searched on the 4:2:2 leaves yet; the 4:2:2 64x64 leaf keeps its `UV_DC_PRED` TX_32X32 fallback. `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+762 / -10): `runWalk` gains trailing `bool chroma444 = false, bool chroma422 = false` (4:2:2 sets `cw = W / 2`, `ch = H`, `chromaSlots = 2`); `ReadCtx` gains `bool chroma422` and scans `uscan8x16[128]` / `uscan4x8[32]`; `readBack` gains the trailing 4:2:2 flags. `ReadCtx::leaf`'s 4:2:2 read-back decodes b == 64 as two TX_32X32 TUs per plane stacked vertically (BLOCK_32X64, DC_PRED, uscan32, coeffs `((idx * 2 + tuIdx) * 1024) + i`), b == 16 as one TX_8X16 TU per plane (BLOCK_8X16, searched uvDir, uscan8x16, coeffs `idx * 2048 + i` i < 128) and b == 8 as one TX_4X8 TU per plane (BLOCK_4X8, searched uvDir, uscan4x8, coeffs `idx * 2048 + i` i < 32), checking eob/coeffs/chromaEnergy. New `ChromaTarget422` struct and `chromaTarget422(W, H, px, py, uvMode, angle, cornerDelta = 0, uBase = nullptr, vBase = nullptr, patchW = 1, patchH = 1)` beside `cflTarget420`: a base 4:2:2 walk establishes the reconstructed neighbour edges, the target leaf's chroma block is `lumaB / 2 x lumaB` at half-width/full-height coordinates, the helper mirrors the luma 8x8/16x16 top-right/bottom-left tables and the chroma frame-edge clamps, the prediction is `buildIntraPredictorsUv` at that block size, and the target chroma is the optional base plane (steep gradient `x * 25 + y * 7 + 29`, or `y * 25 + x * 7 + 29` for H) overwritten with the predictor, plus an optional `patchW x patchH` +160 patch at the top-left. Seventeen new cases: 16x16 (V on the steep horizontal gradient, H on the steep vertical gradient, PAETH, angle -3, coded residual V + 4x4 +160 patch on the steep horizontal base, flat 4:2:2 chroma DC control, TR D45 on a non-rightmost leaf, BL D203 on a left-column leaf) and 8x8 (V, H, PAETH, angle -3, coded residual V + 2x2 +160 patch, flat DC control, TR D45, BL D203), plus a 4:2:2 64x64 leaf control that keeps UV_DC_PRED. Fix-forward: the first H fixture used the horizontal gradient `x * 25 + y * 7 + 29` and the first 16x16 coded-residual fixture used the default shallow 4:2:2 base (`x * 7 + y * 3 + 29`); both failed after the implementation because the exact copy's candidate SSE was zero but the frame-start default `txb_skip_cdf` makes the all-zero TX_8X16 chroma estimate about 3,243 units per plane (on the 16x16 residual fixture UV_DC_PRED won RD 23,399,760 vs 24,814,477 at the shallow base). The H fixture now uses the steep mirror gradient `y * 25 + x * 7 + 29` and both coded-residual fixtures use the steep horizontal base `x * 25 + y * 7 + 29` with the 4x4 (16x16) / 2x2 (8x8) +160 patch (comments in the tests record the RD reason). No existing P3-8i..P3-8w test was changed. RED (`red_p3_8x_l6.log`, unmodified P3-8w pipeline + final 17-test file): 17 cases, 3 passed / 14 failed, 4,784 assertions, 4,735 passed / 49 failed. The 3 passes are the flat 4:2:2 16x16 control, the flat 4:2:2 8x8 control and the 4:2:2 64x64 control (the old code already emits UV_DC_PRED there). Failures on the old code (every 4:2:2 leaf emitted UV mode 0 with DC_PRED residuals): 16x16 V 4 checks (`uvModes` 0 vs 1, `eobsU`/`eobsV` 29/29 vs 0/0, chroma diff 144), 16x16 H 4 (`uvModes` 0 vs 2, eobs 100/100, diff 168), 16x16 PAETH 4 (`uvModes` 0 vs 12, eobs 13/13, diff 189), 16x16 angle delta 4 (`uvModes` 0 vs 1, `uvAngles` 0 vs -3, eobs 8/8), 16x16 coded residual 1 (`uvModes` 0 != 0), 16x16 TR 4 (`uvModes` 0 vs 3, eobs 19/19, diff 208), 16x16 BL 4 (`uvModes` 0 vs 7, eobs 27/27, diff 203); 8x8 V 4 (`uvModes` 0 vs 1, eobs 7/7, diff 48), 8x8 H 4 (`uvModes` 0 vs 2, eobs 3/3, diff 4), 8x8 PAETH 3 (`uvModes` 0 vs 12, eobs 5/5), 8x8 angle delta 4 (`uvModes` 0 vs 1, `uvAngles` 0 vs -3, eobs 4/4), 8x8 coded residual 1 (`uvModes` 0 != 0), 8x8 TR 4 (`uvModes` 0 vs 3, eobs 6/6, diff 51), 8x8 BL 4 (`uvModes` 0 vs 7, eobs 14/14, diff 56). GREEN (`green_p3_8x_l6.log`, P3-8x focus: 17 cases / 4,784 assertions). Full l6 (`green_p3_8x_l6_full.log`): 735/735 cases, 1,524,588 assertions (was 718/718, 1,519,804 at P3-8w), 49.0 s. Other suites (`suites_after_p3_8x.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8x.py` 85 cases plus 9 determinism re-checks, `cases=85 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8w CLI `av1_gpu_cli_p3_8w.exe`, new = P3-8x CLI `av1_gpu_cli_p3_8x.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 34 changed streams = 27 8-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (grid80x80 4,975 -> 4,901 B, grid96x80 5,827 -> 5,659 B, grid72x80 4,573 -> 4,498 B, grid88x80 5,291 -> 5,149 B, grid80x96 5,864 -> 5,729 B, grid96x96 6,804 -> 6,581 B, grid88x72 4,686 -> 4,574 B, grid72x88 4,807 -> 4,709 B, grid96x72 5,183 -> 5,018 B, grid88x88 5,529 -> 5,359 B, grid104x88 7,527 -> 7,343 B, grid72x72 4,128 -> 4,085 B, grid104x72 6,536 -> 6,454 B, grid72x104 7,164 -> 7,148 B, grid128x96 9,497 -> 9,283 B, grid80x72 4,422 -> 4,346 B, grid96x88 6,123 -> 5,900 B, grid88x96 6,198 -> 6,004 B, grid72x96 5,337 -> 5,217 B, grid104x80 7,235 -> 7,102 B, grid80x88 5,240 -> 5,111 B, grid88x104 8,135 -> 8,017 B, grid72x112 7,431 -> 7,413 B, grid112x72 6,891 -> 6,805 B, grid80x104 7,744 -> 7,679 B, grid112x80 7,576 -> 7,451 B, grid80x112 8,173 -> 8,120 B) plus 7 explicit 8-bit 4:2:2 chroma targets whose target leaf chroma is the exact independent predictor of its reconstructed edges (target422_16_V 3,443 -> 3,379 B, target422_16_H 3,459 -> 3,379 B, target422_16_PAETH 3,521 -> 3,379 B, target422_8_V 2,631 -> 2,549 B, target422_8_H 2,638 -> 2,549 B, target422_16_V_coded 3,515 -> 3,470 B, target422_8_V_coded 2,650 -> 2,576 B; the coded targets add a +160 top-left patch; every target recon changed, luma SSE unchanged); 51 controls byte-identical: 12 8-bit 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192, 192x192, 104x104, 104x64, 64x104, 104x128 and 128x104, where the 64x64 leaf keeps the UV_DC_PRED TX_32X32 fallback), 8-bit 4:2:0/4:4:4/monochrome grids (6 at 80x80/72x72 plus 4 more 4:2:0 shapes 128x128/72x88/96x80/80x96 and 3 more 4:4:4 shapes 96x80/88x72/128x96), 10 HBD 4:2:2 grids (five 10-bit and five 12-bit), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 6 lossless streams (8-bit 4:2:2/4:4:4/4:2:0, 10-bit 4:4:4/4:2:2, 12-bit 4:2:0). Determinism bytes: grid80x80_C422 4,901; grid72x72_C422 4,085; grid128x96_C422 9,283; target422_16_V 3,379; target422_8_V 2,549; target422_16_V_coded 3,470; ctrl_grid128x128_C422 13,756; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 320.24 s (`ctest_release_p3_8x.log`); Debug ASan CTest 25/25 in 2197.94 s (`ctest_asan_p3_8x.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8x.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8x.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8x.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8x.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8x.log`; doc unchanged); proof part 3 936 cases / 563.5 s (`size3_run_p3_8x.log`; per-run logs `size3_*_p3_8x.log`), part 4 1,392 cases / 865.6 s (`size4_run_p3_8x.log`; per-run logs `size4_*_p3_8x.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8x.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8x.log`).

2027-01-02 update (P3-8y): the mapped CFL chroma search now also runs on the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves (horizontal luma pair average at Q3, CW x CH = 4x8 / 8x16 chroma, TX_4X8 / TX_8X16 DCT_DCT, reference alpha search, UV_CFL_PRED competing against the independent winner); the 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback and CFL stays unsearched there. `src/l6_pipeline/md_cfl.h` / `src/l6_pipeline/md_cfl.cpp` (+8 / +15): new `mdc::cflLumaSubsampling422Lbd(input, input_stride, output_q3, width, height)`, the mapped 4:2:2 CFL AC input (ss_x = 1, ss_y = 0): for each row, every chroma column takes the average of its two horizontal luma samples at Q3 (`(input[2 * i] + input[2 * i + 1]) << 2`) into `output_q3` at stride `kCflBufLine`; the caller then runs the landed `subtractAverage` over the CW x CH chroma block (round_offset `(CW * CH) >> 1`, `num_pel_log2` = log2(CW * CH)). The pinned reference only carries the 4:2:0 luma subsampling (`intra_prediction.c:421-443`), so this has the same mapped-extension status as the P3-8u 4:4:4 AC input. `src/l6_pipeline/pipeline.cpp` (+246 / -14): `KeyframeChromaChoiceRectT<CW, CH>` gains `cflAlphaIdx` / `cflAlphaSigns`; `chooseKeyframeChroma422<CW, CH, LB>` gains trailing `const std::uint8_t* lumaRecon = nullptr, int lumaStride = 0`. When `lumaRecon != nullptr` the function runs the CFL candidate after the independent search: mapped 4:2:2 AC via `mdc::cflLumaSubsampling422Lbd(lumaRecon, lumaStride, acQ3, CW, CH)` then `mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, LB == 16 ? 7 : 5)`; per-plane full loop `evalCflPlane(comp, alphaQ3, &ev)` = `mdc::cflPredictLbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, 8, CW, CH)` over the `DC_PRED` base `predict(cands[0], dcPred)`, residual against `srcBuf`, `fwdTxfm2d8x16`/`quantizeFp8x16`/`invTxfm2dAdd8x16` with `g.uscan8x16` (LB = 16, TX_8X16) or `fwdTxfm2d4x8`/`quantizeFp4x8`/`invTxfm2dAdd4x8` with `g.uscan4x8` (LB = 8, TX_4X8) at DCT_DCT, reconstruction SSE, and per-plane `txbEstimateCoeffBits` (`kComponentChromaCb` / `kComponentChromaCr`, `txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = 0, fixed zero skip/dc-sign contexts). The alpha search mirrors `md_cfl_rd_pick_alpha`: zero-alpha initialization over both joint signs of the other plane with `me.cflAlphaFacBits`, all 16 magnitudes x 2 signs x 2 planes with `kCflItrTh = 2` early exit, `CFL_JOINT_SIGNS` totals with `modeRd` (`intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]`), and `cflIdxToAlpha` for the chosen joint sign. The final CFL full loop computes `cflDist`/`cflBits` and `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, true, 0, 0)`; UV_CFL_PRED replaces the independent winner when `cflCost <= bestCost` (ties select CFL, `check_best_indepedant_cfl` :3850-3958), storing `uvMode`, `angle = 0`, `txType = DCT_DCT`, the alphas, eobs, coefficients and reconstructed CFL chroma in `predU`/`predV`. Wiring: the 4:2:2 call sites in `encodeKeyframeGridLeaf16` / `encodeKeyframeGridLeaf8` pass `lumaRec, 16` / `lumaRec, 8`; the `writeCflAlphas` call now takes `chroma422Chosen` as the third source of `cflAlphaIdx`/`cflAlphaSigns` (16x16 after the UV mode; 8x8 under `chromaChosen || chroma444Chosen || chroma422Chosen`). The chosen 4:2:2 path already emits `writeBlockCoeffs` with `uv2y(uvMode)` (UV_CFL_PRED folds to DC_PRED) and the choice's tx type, now DCT_DCT for CFL. Emission: the 4:2:2 leaf UV mode/angle symbols already carry `cfl_allowed = 1`; on a CFL win `writeCflAlphas` writes the joint sign and the nonzero magnitude symbols right after the UV mode, `writeUvAngleDelta` writes the CFL angle row, and the chroma coefficients go through the matched `TX_8X16`/`BLOCK_8X16` (16x16 leaf) or `TX_4X8`/`BLOCK_4X8` (8x8 leaf) `writeBlockCoeffs` call with `uv2y(UV_CFL_PRED) = DC_PRED` and `DCT_DCT`. When CFL loses, the 4:2:2 leaf emits the independent winner exactly as at P3-8x. 4:2:0, 4:4:4, HBD, monochrome, lossless, the 4:2:2 64x64 fallback and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference only carries the 4:2:0 luma subsampling for CFL (`intra_prediction.c:421-443`) and hardcodes 4:2:0 chroma geometry in its CFL alpha search / independent search (`product_coding_loop.c:3500-3631`, `:7466-7734`), so the 4:2:2 CFL path is the same CFL algorithm mapped to AV1-spec 4:2:2 geometry: horizontal-only luma subsampling at Q3 (`(a + b) << 2`), `subtractAverage` over the CW x CH chroma block, the reference alpha search over the 4:2:2 plane residual, and the leaf's `TX_8X16`/`TX_4X8` DCT_DCT transforms. The 8-bit 4:2:2 64x64 leaf (two TX_32X32 chroma TUs per plane) keeps its UV_DC_PRED fallback and does not search CFL. Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate; HBD 4:2:2 and the full reference-shaped HBD full-RD low-delay P decision remain open. `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+263): new `CflTarget422` struct and `cflTarget422(W, H, px, py, alphaU, alphaV, yOverride = nullptr, cornerDelta = 0, patchW = 1, patchH = 1)` beside `cflTarget444`: a first 4:2:2 walk with a flat-128 chroma base establishes the target leaf's luma reconstruction, the mapped 4:2:2 AC input is the horizontal pair average at Q3 minus the block average over the CW x CH chroma block (CW = lumaB / 2, CH = lumaB), and the target chroma region is the exact CFL prediction `clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6))`, with an optional top-left patch. Six new pipeline cases: 16x16 leaf CFL with alphas (4, -3) (joint sign 6, index 0x32; exact 8x16 recon match), 16x16 leaf CFL with a zero-sign U plane (0, +4 -> sign 1, index 0x03; U stays 128), 8x8 leaf CFL with alphas (3, 2) (sign 7, index 0x21; exact 4x8 recon match), 16x16 leaf coded residual under CFL (+40 4x4 patch, eobs > 0, DCT_DCT TX_8X16 read-back), flat 4:2:2 chroma with luma AC keeping the independent UV_DC_PRED winner, and a 4:2:2 64x64 leaf CFL control (`uvModes` != UV_CFL_PRED, `cflSigns`/`cflIdx` -1). `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (+39): one primitive case `P3-8y mapped cfl_luma_subsampling_422: horizontal pair average at Q3` checking the 8x16 (16x16 luma leaf) and 4x8 (8x8 luma leaf) outputs plus the untouched samples outside the written region. No existing P3-8i..P3-8x test was changed. RED: first a compile-failure RED on the old tree (`red_p3_8y_step1_build.log`): the new primitive test fails with `error C2039: 'cflLumaSubsampling422Lbd': is not a member of 'pipeline::mdc'` / `error C3861` at `test_p3_4_full_loop.cpp(1219)` and `(1234)`. After adding only the primitive (`green_p3_8y_primitive.log`: 1 case, 6 assertions passed), the behavioural RED on the unmodified P3-8x pipeline + final test file (`red_p3_8y_l6.log`): 7 cases, 3 passed / 4 failed, 1,537 assertions, 94 failed. The 3 passes are the primitive test, the flat 4:2:2 16x16 control and the 4:2:2 64x64 control; the four CFL cases fail on the old code (old 4:2:2 leaves emitted the independent winner UV_DC_PRED with no CFL): 16x16 CFL 26 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobsU`/`eobsV` 5/5 vs 0/0, 21 reconU sample mismatches), 16x16 zero-sign U 25 (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 0x03, `eobsV` 5 vs 0, 21 reconV sample mismatches; U flat 128 matched), 8x8 CFL 40 (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21, `eobsU`/`eobsV` 5/5 vs 0/0, 26 reconU + 9 reconV sample mismatches), 16x16 coded residual 3 (`uvModes` 0 vs 13, `cflSigns`/`cflIdx` -1 vs >= 0). GREEN (`green_p3_8y_l6.log`, P3-8y focus: 7 cases / 1,537 assertions). Full l6 (`green_p3_8y_l6_full.log`): 742/742 cases, 1,526,125 assertions (was 735/735, 1,524,588 at P3-8x), 50.4 s. Other suites (`suites_after_p3_8y.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841). `probe_p3_8y.py` 89 cases plus 12 determinism re-checks, `cases=89 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8x CLI `av1_gpu_cli_p3_8x.exe`, new = P3-8y CLI `av1_gpu_cli_p3_8y.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 31 changed streams = all 27 8-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (grid80x80 4,901 -> 4,901 B, grid96x80 5,659 -> 5,657 B, grid72x80 4,498 -> 4,500 B, grid88x80 5,149 -> 5,151 B, grid80x96 5,729 -> 5,728 B, grid96x96 6,581 -> 6,575 B, grid88x72 4,574 -> 4,580 B, grid72x88 4,709 -> 4,708 B, grid96x72 5,018 -> 5,021 B, grid88x88 5,359 -> 5,359 B, grid104x88 7,343 -> 7,345 B, grid72x72 4,085 -> 4,089 B, grid104x72 6,454 -> 6,456 B, grid72x104 7,148 -> 7,147 B, grid128x96 9,283 -> 9,280 B, grid80x72 4,346 -> 4,348 B, grid96x88 5,900 -> 5,900 B, grid88x96 6,004 -> 5,991 B, grid72x96 5,217 -> 5,217 B, grid104x80 7,102 -> 7,102 B, grid80x88 5,111 -> 5,113 B, grid88x104 8,017 -> 8,014 B, grid72x112 7,413 -> 7,415 B, grid112x72 6,805 -> 6,807 B, grid80x104 7,679 -> 7,689 B, grid112x80 7,451 -> 7,451 B, grid80x112 8,120 -> 8,124 B) plus 4 explicit mapped 4:2:2 CFL targets whose target leaf chroma is the exact CFL prediction built from the leaf's luma reconstruction (cfl422_16 733 -> 727 B, cfl422_16_zeroU 730 -> 727 B, cfl422_16_coded 764 -> 762 B with a +40 top-left 4x4 patch, cfl422_8 541 -> 537 B; every CFL target recon changed, luma SSE unchanged: 832,642 for the 16x16 targets and 824,795 for the 8x8 target); 58 controls byte-identical: the 7 P3-8x explicit 8-bit 4:2:2 independent-predictor targets (target422_16_V/H/PAETH 3,379 B, target422_8_V/H 2,549 B, target422_16_V_coded 3,470 B, target422_8_V_coded 2,576 B; the independent exact copy still beats CFL), 12 8-bit 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192, 192x192, 104x104, 104x64, 64x104, 104x128 and 128x104), 8-bit 4:2:0/4:4:4/monochrome grids (6 at 80x80/72x72 plus 4 more 4:2:0 shapes 128x128/72x88/96x80/80x96 and 3 more 4:4:4 shapes 96x80/88x72/128x96), 10 HBD 4:2:2 grids (five 10-bit and five 12-bit), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 6 lossless streams (8-bit 4:2:2/4:4:4/4:2:0, 10-bit 4:4:4/4:2:2, 12-bit 4:2:0). Determinism bytes: grid80x80_C422 4,901; grid72x72_C422 4,089; grid128x96_C422 9,280; target422_16_V 3,379; target422_8_V 2,549; target422_16_V_coded 3,470; cfl422_16 727; cfl422_16_coded 762; cfl422_8 537; ctrl_grid128x128_C422 13,756; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 328.04 s (`ctest_release_p3_8y.log`); Debug ASan CTest 25/25 in 2165.67 s (`ctest_asan_p3_8y.log`; pre-existing `golden_gen` link/compile errors `golden_a3w` `IMPLIES` in `asan_build_p3_8y.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8y.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8y.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8y.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8y.log`; doc unchanged); proof part 3 936 cases / 575.5 s (`size3_run_p3_8y.log`; per-run logs `size3_*_p3_8y.log`), part 4 1,392 cases / 870.7 s (`size4_run_p3_8y.log`; per-run logs `size4_*_p3_8y.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8y.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8y.log`).

2027-01-02 update (P3-8z): the mapped independent chroma UV mode search now runs on the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves (4x8 / 8x16 chroma blocks at half-width/full-height coordinates, TX_4X8 / TX_8X16, mapped luma 8x8/16x16 availability, reference HIGHBD_VAR(8, 16) / HIGHBD_VAR(4, 8) variance); the HBD 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback and CFL stays unsearched on HBD 4:2:2. `src/l9_analysis/temporal_filter.h` / `src/l9_analysis/temporal_filter.cpp` (+10 / +25): two verbatim reference `HIGHBD_VAR` instances, `highbd10Var8x16` (`HIGHBD_VAR(8, 16)`, `svt_psnr.c:176`) and `highbd10Var4x8` (`HIGHBD_VAR(4, 8)`, `svt_psnr.c:179`) - the `fn_ptr->vf_hbd_10` targets for the 8x16 / 4x8 chroma blocks of the HBD 4:2:2 16x16 / 8x8 luma leaves (`BLOCK_8X16` / `BLOCK_4X8`). Both reuse the landed `highbd10VarCore` accumulation and `ROUND_POWER_OF_TWO` dispatch shifts (`*sse = (sseLong + 8) >> 4`, `sum = (sumLong + 2) >> 2`, `var = sse - sum * sum / (W * H)` clamped at 0). `src/l6_pipeline/pipeline.cpp` (+368 / -8): new `KeyframeChromaChoiceRectHb<CW, CH>` struct carrying `uvMode`, `angle`, `txType`, `eobU`/`eobV`, `qcU`/`dqU`/`qcV`/`dqV` and `predU`/`predV` (`CW * CH` entries: 128 for the 16x16 leaf's 8x16 chroma, 32 for the 8x8 leaf's 4x8 block). New `chooseKeyframeChroma422Hb<CW, CH, LB>(me, lambda, qt, scan, srcU, srcV, reconU, reconV, cw, ch, width, height, px, py, lumaRow, bd, aboveUv, leftUv, out)` after `chooseKeyframeChroma420Hb`: chroma at half-width/full-height coordinates (`uvX = px / 2`, `uvY = py`), `CW`/`CH` = 8/16 at `LB = 16` and 4/8 at `LB = 8`; mapped luma 8x8/16x16 availability via `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx(px, py, LB, 0, 0, width, height)` clamped to `cw`/`ch`; neighbour UV modes passed from `uvModeAbove[(px / 2) / 4]`/`uvModeLeft[py / 4]` through `intra::uv2y`. Candidate set and search mirror the 4:2:0 HBD search: 61 candidates (13 UV modes, 7 angle deltas for the eight directional modes), fast loop `analysis::temporal::highbd10Var8x16` (LB = 16) or `highbd10Var4x8` (LB = 8) summed over Cb and Cr plus the reference stable selection sort, a 16-candidate full loop with `UV_DC_PRED` always tested, `intra::buildIntraPredictorsHigh` at `CW x CH`, `l16_rdo::getIntraUvTxType(uv, txSizeInt, 1)`, `highbdFwdTxfmHb`/`quantizeFpHb` with `scan8x16` / `scan4x8` and `invTxfm2dAddHb8x16` (TX_8X16) or `invTxfm2dAddHb` with `TxSize::TX_4X8` (TX_4X8), `txbEstimateCoeffBits` (`txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = UV-derived tx type, `kComponentChroma`), `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, false, 0, 0)` and `RDCOST(lambda, tout.cb + tout.cr + uvRate, sse << 4)` with strict `<`. Wiring: the HBD 16x16 and 8x8 lossy leaf lambdas run the mapped search after the 4:4:4 block and before the 4:2:0 block when `!monochrome && chroma422 && txtTables`, with `lumaRow` = `fimodeToIntraMode[choice.filterIntra]` for filter-intra and `choice.mode` otherwise; the chosen UV mode and angle feed `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (the condition gains `chroma422Chosen`). The chosen 4:2:2 path updates `uvModeAbove`/`uvModeLeft` (2x4 chroma mi for 8x16, 1x2 for 4x8), emits `writeBlockCoeffs(..., scan8x16, TX_8X16, BLOCK_8X16, ...)` or `(..., scan4x8, TX_4X8, BLOCK_4X8, ...)` with `COMPONENT_CHROMA`, `uv2y(uvMode)` and the choice's tx type, reconstructs the 8x16/4x8 chroma from `predU`/`predV`, and returns; the old HBD 4:2:2 DC fallback remains the `else` path. The HBD 4:2:2 64x64 leaf (two TX_32X32 TUs per plane) keeps its `UV_DC_PRED` fallback; CFL is not searched on HBD 4:2:2. Emission: HBD 4:2:2 leaf UV mode/angle use the existing `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (BLOCK_16X16 / BLOCK_8X8); chroma coefficients use the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` `writeBlockCoeffs` path and the UV-derived tx type, and reconstruction comes from the search `predU`/`predV`. The HBD 4:2:2 64x64 fallback, the HBD 4:2:0/4:4:4/monochrome leaves, every 8-bit stream, lossless and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference hardcodes 4:2:0 chroma subsampling (ss_x = ss_y = 1, `enc_intra_prediction.c:442-443`) and 4:2:0 chroma geometry in `search_best_independent_uv_mode` (`product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:2:2 geometry (ss_x = 1, ss_y = 0), not a verbatim SVT 4:2:2 path; the two highbd_10 variance instances it consumes (`HIGHBD_VAR(8, 16)`, `HIGHBD_VAR(4, 8)`) are verbatim reference instances. The HBD 4:2:2 64x64 leaf keeps its `UV_DC_PRED` TX_32X32 fallback, and CFL remains unsearched on the HBD 4:2:2 leaves. Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+433 / -9): `runTxt` gains a trailing `chroma422` flag after `chroma444` and the 4:2:2 chroma height `H`; `readHbdChromaTile` gains a `chroma422` mode that reads the 4:2:2 chroma layout: a 64x64 leaf as two `TX_32X32`/`BLOCK_32X64` TUs per plane stacked vertically, a 16x16 leaf as one `TX_8X16`/`BLOCK_8X16` TU per plane and an 8x8 leaf as one `TX_4X8`/`BLOCK_4X8` TU per plane, at half-width/full-height coordinates with `uv2y(uvMode)` and the default rectangular scans. New `fillChroma422Hbd` and `HbdChromaTarget422` / `hbdChromaTarget422(W, H, px, py, uvMode, angle, cornerDelta, bd, expectedLeaves, uBase, vBase, patchW, patchH)` builder: a first 4:2:2 walk establishes the reconstructed 4:2:2 chroma edges and neighbour UV modes (mapped luma 8x8/16x16 availability tables and frame-edge clamps); the target 8x16 / 4x8 chroma block is the exact independent predictor of those edges. Nine new cases: 10-bit 16x16 leaf UV_V_PRED vertical copy (exact 8x16 recon match), 16x16 UV_H_PRED horizontal copy, 16x16 UV_PAETH_PRED copy, 16x16 UV_V_PRED angle delta +3, 16x16 coded residual under UV_V_PRED with a +192 2x2 corner patch (eobsU/eobsV > 0, TX_8X16), 10-bit 8x8 leaf UV_V_PRED vertical copy (exact 4x8 recon match), 12-bit 16x16 leaf UV_V_PRED vertical copy, flat 4:2:2 chroma keeping UV_DC_PRED, and a 4:2:2 64x64 leaf control keeping UV_DC_PRED. `src/l9_analysis/tests/test_temporal.cpp` (+91): new case `l9 temporal highbd10Var8x16 and highbd10Var4x8 instances` with an independent oracle, poison-carrier windows, zero-residual and constant-offset checks (sse 200 for 128 samples x 25 and 50 for 32 samples x 25) for both new variance instances. No existing P3-8i..P3-8y test was changed. RED: first a compile-failure RED for the l9 primitives (`red_p3_8z_l9_step1_build.log`): `error C2039: 'highbd10Var8x16': is not a member of 'analysis::temporal'` and `'highbd10Var4x8'` plus `error C3861` at `test_temporal.cpp(2320)`, `(2321)`, `(2353)`, `(2360)`, `(2367)`; after adding the l9 primitives (`green_p3_8z_l9_primitive.log`: 1 case, 16 assertions passed), the behavioural RED on the unmodified P3-8y pipeline + final l6 test file (`red_p3_8z_l6.log`): 9 cases, 2 passed / 7 failed, 871 assertions, 22 failed. The 2 passes are the flat 4:2:2 HBD control and the 4:2:2 64x64 control; the seven searched families fail on the old code (old HBD 4:2:2 leaves emitted UV_DC_PRED with TX_8X16/TX_4X8 DC residuals): 10-bit 16x16 V (`uvModes` 0 vs 1, `eobsU`/`eobsV` 29/29 vs 0/0, 256 recon sample mismatches), 16x16 H (`uvModes` 0 vs 2, `eobsU`/`eobsV` 1/1 vs 0/0), 16x16 PAETH (`uvModes` 0 vs 12, `eobs` 7/7 vs 0/0), 16x16 angle delta (`uvModes` 0 vs 1, `uvAngles` 0 vs 3, `eobs` 38/38 vs 0/0), 16x16 coded residual (`uvModes` 0 vs != 0), 10-bit 8x8 V (`uvModes` 0 vs 1, `eobs` 7/7 vs 0/0, 64 recon sample mismatches), 12-bit 16x16 V (`uvModes` 0 vs 1, `eobs` 29/29 vs 0/0). GREEN (`green_p3_8z_l6.log`, P3-8z focus: 9 cases / 871 assertions; `green_p3_8z_l9_primitive.log`: 1 case / 16 assertions). Full l6 (`green_p3_8z_l6_full.log`): 751/751 cases, 1,526,996 assertions (was 742/742, 1,526,125 at P3-8y), 50.6 s. Full l9 (`green_p3_8z_l9_full.log`): 379/379 cases, 292,356 assertions (was 378/378, 292,340). Other suites (`suites_after_p3_8z.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), av1_cli_tests 79/79 (926,841). `probe_p3_8z.py` 81 cases plus 11 determinism re-checks, `cases=81 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8y CLI `av1_gpu_cli_p3_8y.exe`, new = P3-8z CLI `av1_gpu_cli_p3_8z.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 45 changed streams = all 27 10-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (sizes old -> new: grid80x80 5,034 -> 4,955 B, grid96x80 5,899 -> 5,723 B, grid72x80 4,620 -> 4,542 B, grid88x80 5,354 -> 5,197 B, grid80x96 5,914 -> 5,783 B, grid96x96 6,858 -> 6,636 B, grid88x72 4,747 -> 4,617 B, grid72x88 4,844 -> 4,739 B, grid96x72 5,254 -> 5,075 B, grid88x88 5,578 -> 5,388 B, grid104x88 7,583 -> 7,408 B, grid72x72 4,173 -> 4,123 B, grid104x72 6,608 -> 6,511 B, grid72x104 7,241 -> 7,218 B, grid128x96 9,576 -> 9,361 B, grid80x72 4,480 -> 4,395 B, grid96x88 6,185 -> 5,953 B, grid88x96 6,253 -> 6,044 B, grid72x96 5,375 -> 5,254 B, grid104x80 7,305 -> 7,171 B, grid80x88 5,288 -> 5,155 B, grid88x104 8,235 -> 8,105 B, grid72x112 7,506 -> 7,484 B, grid112x72 6,973 -> 6,879 B, grid80x104 7,826 -> 7,765 B, grid112x80 7,655 -> 7,523 B, grid80x112 8,261 -> 8,209 B) plus all 10 12-bit 4:2:2 grid streams (grid80x80 5,105 -> 5,060 B, grid72x72 4,270 -> 4,250 B, grid128x96 9,706 -> 9,587 B, grid96x80 5,965 -> 5,860 B, grid88x72 4,819 -> 4,761 B, grid80x96 5,998 -> 5,907 B, grid72x88 4,954 -> 4,900 B, grid96x96 6,949 -> 6,809 B, grid104x88 7,646 -> 7,544 B, grid80x112 8,287 -> 8,262 B) plus 8 explicit HBD 4:2:2 chroma targets whose target leaf chroma is the exact independent predictor of its reconstructed edges (10-bit: t422b10_16_V 1,902 -> 1,844 B, t422b10_16_H 1,899 -> 1,844 B, t422b10_16_PAETH 1,904 -> 1,844 B, t422b10_8_V 1,440 -> 1,400 B, t422b10_16_V_coded 1,934 -> 1,880 B and t422b10_8_V_coded 1,451 -> 1,415 B with a +160 10-bit top-left patch; 12-bit: t422b12_16_V 1,927 -> 1,904 B, t422b12_8_V 1,490 -> 1,478 B; every target recon changed, luma SSE unchanged: 13,383,979 for the 10-bit 16x16 targets, 13,252,573 for the 10-bit 8x8 target, 214,994,666 for t422b12_16_V and 212,667,513 for t422b12_8_V); 36 controls byte-identical: 16 8-bit streams (grid80x80/72x72/128x96/88x96 4:2:2, 80x80/72x72/128x96 4:2:0, 80x80/72x72/88x96 4:4:4, 80x80/72x72 monochrome and 5 lossless streams), 8 HBD 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 192x128 and 104x104 at 10-bit and 12-bit: the HBD 4:2:2 64x64 leaf keeps UV_DC_PRED and two TX_32X32 TUs per plane) and 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72). Determinism bytes: grid80x80_C422p10 4,955; grid72x72_C422p10 4,123; grid128x96_C422p12 9,587; t422b10_16_V 1,844; t422b10_8_V 1,400; t422b10_16_V_coded 1,880; t422b12_16_V 1,904; ctrl_grid128x128_C422p10 13,853; ctrl_grid80x80_C422 4,901; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 321.37 s (`ctest_release_p3_8z.log`); Debug ASan CTest 25/25 in 2221.77 s (`ctest_asan_p3_8z.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_8z.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8z.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8z.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8z.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8z.log`; doc unchanged); proof part 3 936 cases / 568.5 s (`size3_run_p3_8z.log`; per-run logs `size3_*_p3_8z.log`), part 4 1,392 cases / 854.2 s (`size4_run_p3_8z.log`; per-run logs `size4_*_p3_8z.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8z.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8z.log`).

2027-01-02 update (P3-8aa): the mapped CFL chroma search now also runs on the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves (horizontal uint16 luma pair average at Q3, CW x CH = 4x8 / 8x16 chroma, TX_4X8 / TX_8X16 DCT_DCT, reference alpha search, UV_CFL_PRED competing against the independent winner); the HBD 4:2:2 64x64 leaf keeps its UV_DC_PRED TX_32X32 fallback and CFL is not allowed at 64x64. `src/l6_pipeline/md_cfl.h` / `src/l6_pipeline/md_cfl.cpp` (+7 / +19): new `mdc::cflLumaSubsampling422Hbd(input, input_stride, output_q3, width, height)`, the HBD twin of the mapped 4:2:2 CFL AC input: each chroma sample is the average of its two horizontal uint16 luma samples at Q3 (`(a + b) << 2`; 12-bit ceiling 4095 + 4095 = 8190, << 2 = 32760 fits int16) at stride `kCflBufLine`; the caller then runs `subtractAverage` over the CW x CH chroma block. Same mapped-extension status as the LBD 4:2:2 and the 4:4:4 AC inputs (the pinned reference only carries 4:2:0 subsampling, `intra_prediction.c:437-445`). `src/l6_pipeline/pipeline.cpp` (+245 / -14): `KeyframeChromaChoiceRectHb<CW, CH>` gains `cflAlphaIdx` / `cflAlphaSigns`; `chooseKeyframeChroma422Hb<CW, CH, LB>` gains trailing `const std::uint16_t* lumaRecon = nullptr, int lumaStride = 0`. When `lumaRecon != nullptr` the function runs the CFL candidate after the independent search: mapped 4:2:2 HBD AC via `mdc::cflLumaSubsampling422Hbd(lumaRecon, lumaStride, acQ3, CW, CH)` then `mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, LB == 16 ? 7 : 5)`; per-plane full loop `evalCflPlane(comp, alphaQ3, &ev)` = `mdc::cflPredictHbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, bd, CW, CH)` over the `DC_PRED` base `predict(cands[0], dcPred)`, residual against `srcBuf`, HBD transform `highbdFwdTxfmHb` (`TxfmParamHb`, `TX_8X16`/`TX_4X8`, `bd`, `isHbd = 1`) + `quantizeFpHb` with `scan8x16`/`scan4x8` + `invTxfm2dAddHb8x16` (TX_8X16) or `invTxfm2dAddHb` (TX_4X8) at DCT_DCT, reconstruction SSE, and per-plane `txbEstimateCoeffBits` (`kComponentChromaCb`/`kComponentChromaCr`, `txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = 0, fixed zero skip/dc-sign contexts). The alpha search mirrors `md_cfl_rd_pick_alpha`: zero-alpha initialization over both joint signs of the other plane with `me.cflAlphaFacBits`, all 16 magnitudes x 2 signs x 2 planes with `kCflItrTh = 2` early exit, `CFL_JOINT_SIGNS` totals with `modeRd` (`intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]`), `cflIdxToAlpha` for the chosen joint sign. The final CFL full loop computes `cflDist`/`cflBits` and `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, true, 0, 0)`; UV_CFL_PRED replaces the independent winner when `cflCost <= bestCost` (ties select CFL), storing `uvMode`, `angle = 0`, `txType = DCT_DCT`, the alphas, eobs, coefficients and reconstructed CFL chroma in `predU`/`predV`. Wiring: the HBD 4:2:2 call sites pass `lumaRec, 16` / `lumaRec, 8`; the inherited `writeCflAlphas` call gains `chroma422Chosen` as the third source of `cflAlphaIdx`/`cflAlphaSigns` in both HBD writers. The chosen 4:2:2 path already emits `writeBlockCoeffs` with `uv2y(uvMode)` (UV_CFL_PRED folds to DC_PRED) and the choice's tx type, now DCT_DCT for CFL. Emission: on a CFL win `writeCflAlphas` writes the joint sign and nonzero magnitude symbols right after the UV mode, `writeUvAngleDelta` writes the CFL angle row, and the chroma coefficients go through the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` `writeBlockCoeffs` path with `uv2y(UV_CFL_PRED) = DC_PRED` and `DCT_DCT`. When CFL loses, the HBD 4:2:2 leaf emits the independent winner exactly as at P3-8z. The HBD 4:2:2 64x64 fallback, HBD 4:2:0/4:4:4/monochrome, every 8-bit stream, lossless and the legacy path are byte-identical. Named deviation / mapping note: the pinned SVT reference only carries the 4:2:0 HBD luma subsampling for CFL (`intra_prediction.c:437-445`) and 4:2:0 chroma geometry in its CFL alpha search (`product_coding_loop.c:3500-3631`), so the HBD 4:2:2 CFL path is the same CFL algorithm mapped to AV1-spec 4:2:2 geometry: horizontal-only uint16 luma subsampling at Q3 (`(a + b) << 2`), `subtractAverage` over the CW x CH chroma block, the reference alpha search over the 4:2:2 plane residual, and the leaf's `TX_8X16`/`TX_4X8` DCT_DCT transforms. The HBD 4:2:2 64x64 leaf keeps its `UV_DC_PRED` fallback; CFL is not allowed at 64x64 (`rd_cost.c:483`). Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate; the full reference-shaped HBD full-RD low-delay P decision remains open. `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+288): new `CflTarget422Hbd` struct and `cflTarget422Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta = 0, patchW = 1, patchH = 1)` builder: a first 4:2:2 walk with flat mid-grey chroma (`1 << (bd - 1)`) and `hbdLumaTileBump` establishes the target leaf's luma reconstruction; the mapped 4:2:2 AC input is the horizontal uint16 pair average at Q3 minus the block average over the CW x CH chroma block (CW = lumaB / 2, CH = lumaB), and the target chroma region is the exact HBD CFL prediction `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, with an optional 10-bit-unit scaled corner patch. Seven new pipeline cases: 10-bit 16x16 leaf CFL with alphas (4, -3) (joint sign 6, index 0x32; exact 8x16 recon match), 16x16 leaf CFL with a zero-sign U plane (0, +4 -> sign 1, index 0x03; U stays mid), 10-bit 8x8 leaf CFL with alphas (3, 2) (sign 7, index 0x21; exact 4x8 recon match), 16x16 leaf coded residual under CFL (+40 4x4 patch; eobsU/eobsV > 0; DCT_DCT TX_8X16 read-back), flat 4:2:2 chroma with luma AC keeping the independent UV_DC_PRED winner, 12-bit 16x16 leaf CFL with alphas (4, -3) (sign 6, index 0x32; exact recon match), and a 4:2:2 64x64 leaf control never selecting CFL (`cflSigns`/`cflIdx` -1). `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (+53): one primitive case `P3-8aa mapped cfl_luma_subsampling_422_hbd: horizontal pair average at Q3` covering the 8x16 and 4x8 outputs, the 12-bit ceiling pair (4095 + 4095 -> 32760) and untouched samples outside the written region. No existing P3-8i..P3-8z test was changed. RED: first a compile-failure RED (`red_p3_8aa_step1_build.log`): `error C2039: 'cflLumaSubsampling422Hbd': is not a member of 'pipeline::mdc'` / `error C3861` at `test_p3_4_full_loop.cpp(1259)`, `(1275)`, `(1285)`; after adding only the primitive (`green_p3_8aa_primitive.log`: 1 case, 7 assertions passed), the behavioural RED on the unmodified P3-8z pipeline + final l6 test file (`red_p3_8aa_l6.log`): 8 cases, 3 passed / 5 failed, 1,239 assertions, 578 failed. The 3 passes are the primitive test, the flat 4:2:2 HBD control and the 4:2:2 64x64 control; the five CFL cases fail on the old code (old HBD 4:2:2 leaves emitted the independent winner with no CFL): 10-bit 16x16 CFL 189 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobsU`/`eobsV` nonzero vs 0/0, 90 recU + 94 recV mismatches), 16x16 zero-sign U 94 (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 0x03, `eobsV` nonzero vs 0, 90 recV mismatches; U mid matched), 8x8 CFL 49 (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21, `eobsU`/`eobsV` nonzero vs 0/0, 28 recU + 16 recV mismatches), 16x16 coded residual 3 (`uvModes` 0 vs 13, `cflSigns`/`cflIdx` -1 vs >= 0), 12-bit 16x16 CFL 243 (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobs` nonzero vs 0/0, 124 recU + 114 recV mismatches). GREEN (`green_p3_8aa_l6.log`, P3-8aa focus: 8 cases / 1,239 assertions; `green_p3_8aa_primitive.log`: 1 case / 7 assertions). Full l6 (`green_p3_8aa_l6_full.log`): 759/759 cases, 1,528,235 assertions (was 751/751, 1,526,996 at P3-8z), 53.6 s. Other suites (`suites_after_p3_8aa.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (926,841). `probe_p3_8aa.py` 80 cases plus 12 determinism re-checks, `cases=80 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8z CLI `av1_gpu_cli_p3_8z.exe`, new = P3-8aa CLI `av1_gpu_cli_p3_8aa.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 49 changed streams = 26 of the 27 10-bit 4:2:2 grid streams (grid128x96 unchanged 9,361 B; grid80x80 4,955 -> 4,954 B, grid96x80 5,723 -> 5,727 B, grid72x80 4,542 -> 4,538 B, grid88x80 5,197 -> 5,197 B, grid80x96 5,783 -> 5,782 B, grid96x96 6,636 -> 6,636 B, grid88x72 4,617 -> 4,621 B, grid72x88 4,739 -> 4,737 B, grid96x72 5,075 -> 5,084 B, grid88x88 5,388 -> 5,388 B, grid104x88 7,408 -> 7,408 B, grid72x72 4,123 -> 4,124 B, grid104x72 6,511 -> 6,513 B, grid72x104 7,218 -> 7,219 B, grid80x72 4,395 -> 4,396 B, grid96x88 5,953 -> 5,956 B, grid88x96 6,044 -> 6,047 B, grid72x96 5,254 -> 5,251 B, grid104x80 7,171 -> 7,170 B, grid80x88 5,155 -> 5,152 B, grid88x104 8,105 -> 8,107 B, grid72x112 7,484 -> 7,487 B, grid112x72 6,879 -> 6,881 B, grid80x104 7,765 -> 7,765 B, grid112x80 7,523 -> 7,522 B, grid80x112 8,209 -> 8,205 B), all 10 12-bit 4:2:2 grid streams (grid80x80 5,060 -> 5,074 B, grid72x72 4,250 -> 4,270 B, grid128x96 9,587 -> 9,619 B, grid96x80 5,860 -> 5,911 B, grid88x72 4,761 -> 4,807 B, grid80x96 5,907 -> 5,933 B, grid72x88 4,900 -> 4,915 B, grid96x96 6,809 -> 6,872 B, grid104x88 7,544 -> 7,570 B, grid80x112 8,262 -> 8,276 B) plus 7 explicit HBD 4:2:2 CFL targets whose target leaf chroma is the exact HBD CFL prediction built from the leaf's luma reconstruction (10-bit: cfl422b10_16 613 -> 607 B, cfl422b10_16_zeroU 610 -> 607 B, cfl422b10_16_coded 614 -> 612 B with a +40 10-bit top-left 4x4 patch, cfl422b10_8 485 -> 481 B, cfl422b10_8_coded 498 -> 498 B (same size, different bytes; +160 10-bit patch); 12-bit: cfl422b12_16 639 -> 632 B, cfl422b12_8 514 -> 510 B; every CFL target recon changed, luma SSE unchanged: 5,192,033 for the 10-bit 16x16 targets, 5,074,176 for the 10-bit 8x8 targets, 83,725,654 for cfl422b12_16 and 81,443,177 for cfl422b12_8) plus 6 of the 8 P3-8z explicit independent-predictor 4:2:2 targets (t422b10_16_V 1,847 -> 1,844 B, t422b10_16_H 1,846 -> 1,844 B, t422b10_16_PAETH 1,847 -> 1,844 B, t422b10_16_V_coded 1,881 -> 1,881 B (same size, different bytes), t422b12_16_V 1,909 -> 1,904 B, t422b12_8_V 1,478 -> 1,479 B; the exact-copy target leaf keeps its independent mode as the P3-8z unit tests confirm, while other 8x8/16x16 leaves in those grids now test CFL and can win on them; t422b10_8_V 1,400 B and t422b10_8_V_coded 1,415 B stayed identical); 28 strict controls byte-identical: 8 HBD 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 192x128 and 104x104 at 10-bit and 12-bit; CFL is not allowed at 64x64), 6 8-bit grids (4:2:2 80x80/72x72/128x96, 4:2:0 80x80, 4:4:4 96x80, monochrome 80x80), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 4 lossless streams (8-bit 4:2:2, 10-bit 4:2:2, 12-bit 4:2:2, 8-bit 4:4:4). Determinism bytes: grid80x80_C422p10 4,954; grid72x72_C422p10 4,124; grid128x96_C422p12 9,619; cfl422b10_16 607; cfl422b10_16_coded 612; cfl422b10_8 481; cfl422b12_16 632; t422b10_16_V 1,844; ctrl_grid128x128_C422p10 13,853; ctrl_grid80x80_C422 4,901; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444p10 9,018. No committed artifact changed. Gates: Release CTest 25/25 in 337.64 s (`ctest_release_p3_8aa.log`); Debug ASan CTest 25/25 in 2254.70 s (`ctest_asan_p3_8aa.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_8aa.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8aa.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8aa.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8aa.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8aa.log`; doc unchanged); proof part 3 936 cases / 588.4 s (`size3_run_p3_8aa.log`; per-run logs `size3_*_p3_8aa.log`), part 4 1,392 cases / 883.3 s (`size4_run_p3_8aa.log`; per-run logs `size4_*_p3_8aa.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8aa.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8aa.log`).

2027-01-02 update (P3-9a): the 8-bit generic keyframe grid now codes keyframes in TX_MODE_SELECT. `EcFrameContext` gains the tx_size / txfm_partition CDF families and the keyframe intra tx-size surface (`kfTxSizeContext`, `setKfTxfmCtxs`, `writeKfTxSize` / `readKfTxSize`); the frame-header `tx_mode` bit now follows `frame.txModeSelect` for non-lossless frames; `encodeFrameKeyframeGridQ` / `encodeFrameKeyframeTilesQ` gain trailing `int txModeSelect = 0` and the 8-bit leaf writers emit the depth-0 tx_size symbol (`TX_64X64` / `TX_16X16` / `TX_8X8`) and update the per-mi transform context. Recon, coefficients and eobs are byte-identical old vs new on every probe case; nine committed 8-bit lossy grid artifacts are re-baselined (recon raws unchanged). Probe `probe_p3_9a.py` 79 cases plus 12 determinism re-checks, `ALL_OK=True`, `PROBE_OK=True`: 61 changed 8-bit lossy grid streams (4:2:0/4:4:4/4:2:2/mono, multi-tile, restoration, two-frame all-intra and the 512x512 OBS-like bars/whole-block-bar fixtures; both libdav1d and libaom decode == recon), 18 strict controls byte-identical (pinned 64x64, lossless, HBD grids, low-delay P `--gop 4`). Gates: Release CTest 25/25 in 322.09 s; Debug ASan CTest 25/25 in 2216.66 s; GATE diff 0; FATE 32/0; conformance matrix 72/0/0; proof part 3 936 cases / 575.2 s, part 4 1,392 cases / 861.9 s, 0 failures; legacy probes 16/16 ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 update (P3-9b): the 8-bit generic keyframe grid now searches the luma transform depth on full 64x64 leaves: depth 0 is the existing whole-block TX_64X64 DCT_DCT; depth 1 is four raster-order TX_32X32 DCT_DCT TUs; depth 2 is sixteen TX_16X16 TUs with the P3-7a DTT4_IDTX intra TXT search. Per-TU intra prediction uses the reconstructed samples of earlier TUs and the block-level above/left neighbour modes for the intra edge-filter type; the RD cost is RDCOST(lambda, coeffBits + me.txSizeFacBits[3][ctx][depth], sse << 4); prev_depth_coeff_exit_th = 1 skips deeper depths when the best depth has no coefficients; partial edge blocks keep depth 0 (get_start_end_tx_depth end = 0). The luma mode/angle is still the depth-0 mode-search winner (named heuristic). Luma coefficient storage is 4096 int32 per leaf. Probe `probe_p3_9b.py` 88 cases plus 15 determinism re-checks, `ALL_OK=True`, `PROBE_OK=True`: 57 changed 8-bit lossy grid streams (all with lower luma SSE; OBS bars 7,791,681 -> 53,540, 512x512 16x16 blocks 119,714,390 -> 12,345, 1280x720 215,420,195 -> 6,186,036), 31 controls byte-identical (16x16-leaf-only grids, flat whole-block bars, pinned 64x64, lossless, HBD, low-delay P `--gop 4`); both libdav1d and libaom decode == recon on every old and new stream. Nine committed 8-bit lossy grid OBU+recon pairs re-baselined. Gates: Release CTest 25/25 in 337.14 s; Debug ASan CTest 25/25 in 2252.39 s; GATE diff 0; FATE 32/0; conformance matrix 72/0/0; proof part 3 936 cases / 586.0 s, part 4 1,392 cases / 855.6 s, 0 failures; legacy probes 16/16 ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 update (P3-9c): the 8-bit generic keyframe grid now also searches the luma transform depth on every 16x16 leaf (depth 0 TX_16X16; depth 1 four raster-order TX_8X8 TUs with the P3-7a DTT4_IDTX intra TXT search; depth 2 sixteen TX_4X4 TUs with intra TXT) and every 8x8 leaf (depth 0 TX_8X8; depth 1 four TX_4X4 TUs), in addition to the P3-9b 64x64-leaf search. Per-TU intra prediction uses the reconstructed samples of earlier TUs and the block-level above/left neighbour modes for the intra edge-filter type; top-right and bottom-left availability use the libaom has_tr/has_bl 16x16 and 8x8 tables for sb_size 64 / PARTITION_NONE clamped to the frame and tile. The RD cost is RDCOST(lambda, coeffBits + me.txSizeFacBits[kCat][ctx][depth], sse << 4); prev_depth_coeff_exit_th = 1 skips deeper depths when the best depth has no coefficients; the luma mode/angle remains the depth-0 winner for each leaf size (named heuristic). The CFL candidates at 16x16/8x8 read the winning-depth luma reconstruction. Probe `probe_p3_9c.py` 118 cases plus 18 determinism re-checks, `ALL_OK=True`, `PROBE_OK=True`: 48 changed 8-bit lossy grid streams (all with lower luma SSE), 70 controls byte-identical (all 64x64-leaf-only grids, checkers on 64x64 leaves, flat whole-block bars, tiles with pure 64x64 leaves, restoration 64x64, all-intra, lossless, HBD, low-delay P `--gop 4`); both libdav1d and libaom decode == recon on every old and new stream. Two committed 8-bit lossy keyframe OBU+recon pairs re-baselined (keyframe_176x144 and keyframe_1280x720); every other committed artifact is byte-identical. Gates: Release CTest 25/25 in 337.40 s; Debug ASan CTest 25/25 in 2260.41 s; GATE diff 0; FATE 32/0; conformance matrix 72/0/0; proof part 3 936 cases / 576.4 s, part 4 1,392 cases / 861.4 s, 0 failures; legacy probes 16/16 ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

2027-01-02 latest measured: full Release CTest 25/25 in 337.40 s; full Debug ASan CTest 25/25 in 2260.41 s; FATE PASS 32 / FAIL 0; full l15 rc suite 312/312, 31,611; full l19 encoder suite 84/84 cases, 187,244 assertions; full l17 inter suite 205/205, 167,885; full l7 entropy suite 157/157 cases, 109,055 assertions; full l6 pipeline suite 771/771 cases, 1,530,535 assertions; full l16 rdo suite 458/458 cases, 7,402,982 assertions; full l8 bitstream suite 68/68, 11,585; `av1_cli_tests` 79/79 cases, 1,041,886 assertions; bounded size-matrix probe 16,200 decoder-verified cases, 0 failures (part 3 936 cases / 576.4 s, part 4 1,392 cases / 861.4 s, re-run on the P3-9c code); P3-8l adds CFL chroma search on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves (writeCflAlphas/readCflAlphas CDFs, md_cfl AC-from-luma prediction and alpha search, check_best_indepedant_cfl tie-to-CFL) and re-baselines only keyframe_176x144 (6,802 B, sha 367EE3C5... -> 642BC861...) and keyframe_1280x720 (218,908 -> 218,892 B, 75EA4F00... -> D5104516...), the other six committed grid pairs byte-identical old vs new (probe_p3_8l.py 28 cases plus 2 determinism re-checks PROBE_OK with both decoders == recon), P3-8m adds independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 16x16 lossy leaves (no committed artifact changed; probe_p3_8m.py 18 cases plus 3 determinism re-checks PROBE_OK with both decoders == recon), P3-8n extends the independent chroma UV mode search to the HBD (10/12-bit) 4:2:0 keyframe 8x8 lossy leaves (4x4 chroma block, TX_4X4) and fixes forward the P3-8m chroma top-right/bottom-left frame-edge clamp and the filter-intra UV row (no committed artifact changed; probe_p3_8n.py 23 cases plus 4 determinism re-checks PROBE_OK with both decoders == recon; the old P3-8m CLI's 88x72 recon mismatch is fixed), P3-8o clamps the 8-bit 4:2:0 keyframe 16x16-leaf chroma top-right/bottom-left reference counts to the frame edge (fixing forward the P3-8j..P3-8l read of zero plane padding on partial right/bottom superblock columns: 13 previously decoder-mismatching 8-bit geometries now agree with both decoders; no committed artifact changed; probe_p3_8o.py 42 cases plus 4 determinism re-checks PROBE_OK with both decoders == recon), P3-8p extends independent chroma UV mode search to the HBD 4:2:0 keyframe 64x64 lossy leaves (the single committed HBD artifact re-baselined 2,898 -> 2,831 B with both decoders == new recon; probe_p3_8p.py 32 cases plus 4 determinism re-checks PROBE_OK; 13 HBD streams changed, 19 controls byte-identical), P3-8q extends the independent chroma UV mode search to the 8-bit 4:4:4 keyframe 8x8 lossy leaves (8x8 chroma at luma coordinates, TX_8X8; the 4-slot chroma output stride is fixed forward for the 4:4:4 16x16/8x8 leaves; no committed artifact changed; probe_p3_8q.py 30 cases plus 4 determinism re-checks PROBE_OK with both decoders == recon; 10 C444 streams changed, 20 controls byte-identical), P3-8r extends the independent chroma UV mode search to the HBD (10/12-bit) 4:4:4 keyframe 8x8 lossy leaves (8x8 chroma at luma coordinates, TX_8X8; no committed artifact changed; probe_p3_8r.py 40 cases plus 4 determinism re-checks PROBE_OK with both decoders == recon; 13 HBD C444 streams changed, 27 controls byte-identical), P3-8t extends the independent chroma UV mode search to the HBD (10/12-bit) 4:4:4 keyframe 16x16 lossy leaves (16x16 chroma at luma coordinates, TX_16X16; no committed artifact changed; probe_p3_8t.py 101 cases plus 6 determinism re-checks PROBE_OK with both decoders == recon; 30 HBD C444 streams changed, 71 controls byte-identical), P3-8u adds CFL chroma search on the 8-bit 4:4:4 keyframe 8x8/16x16 lossy leaves (mapped full-resolution luma AC, TX_8X8/TX_16X16; no committed artifact changed; probe_p3_8u.py 71 cases plus 8 determinism re-checks PROBE_OK with both decoders == recon; 16 8-bit C444 streams changed, 55 controls byte-identical), P3-8v adds CFL chroma search on the HBD (10/12-bit) 4:2:0 keyframe 8x8/16x16 lossy leaves (reference HBD 4:2:0 subsampling + bit-depth-clipped prediction, TX_4X4/TX_8X8; no committed artifact changed; probe_p3_8v.py 94 cases plus 8 determinism re-checks PROBE_OK with both decoders == recon; 40 HBD 4:2:0 streams changed (34 grids + 6 targets), 54 controls byte-identical), P3-8w adds CFL chroma search on the HBD (10/12-bit) 4:4:4 keyframe 8x8/16x16 lossy leaves (mapped full-resolution uint16 luma AC at Q3, TX_8X8/TX_16X16; no committed artifact changed; probe_p3_8w.py 125 cases plus 8 determinism re-checks PROBE_OK with both decoders == recon; 60 HBD 4:4:4 streams changed (54 grids + 6 targets), 65 controls byte-identical), P3-8x extends the independent chroma UV mode search to the 8-bit 4:2:2 keyframe 8x8/16x16 lossy leaves (4x8 / 8x16 chroma blocks at half-width/full-height coordinates, TX_4X8 / TX_8X16, mapped luma 8x8/16x16 availability; no committed artifact changed; probe_p3_8x.py 85 cases plus 9 determinism re-checks PROBE_OK with both decoders == recon; 34 8-bit 4:2:2 streams changed (27 grids + 7 targets), 51 controls byte-identical), P3-8y adds mapped CFL chroma search on the 8-bit 4:2:2 keyframe 8x8/16x16 lossy leaves (horizontal-pair luma AC at Q3, CW x CH = 4x8 / 8x16 chroma, TX_4X8 / TX_8X16 DCT_DCT, reference alpha search; no committed artifact changed; probe_p3_8y.py 89 cases plus 12 determinism re-checks PROBE_OK with both decoders == recon; 31 8-bit 4:2:2 streams changed (27 grids + 4 CFL targets), 58 controls byte-identical), P3-8z maps the independent chroma UV mode search onto the HBD (10/12-bit) 4:2:2 keyframe 8x8/16x16 lossy leaves (4x8 / 8x16 chroma blocks, TX_4X8 / TX_8X16, reference HIGHBD_VAR(8, 16)/HIGHBD_VAR(4, 8) variance; no committed artifact changed; probe_p3_8z.py 81 cases plus 11 determinism re-checks PROBE_OK with both decoders == recon; 45 HBD 4:2:2 streams changed (37 grids + 8 targets), 36 controls byte-identical), P3-8aa adds mapped CFL chroma search on the HBD (10/12-bit) 4:2:2 keyframe 8x8/16x16 lossy leaves (horizontal uint16 luma pair average at Q3, CW x CH = 4x8 / 8x16 chroma, TX_4X8 / TX_8X16 DCT_DCT, reference alpha search; no committed artifact changed; probe_p3_8aa.py 80 cases plus 12 determinism re-checks PROBE_OK with both decoders == recon; 49 HBD 4:2:2 streams changed (26 of 27 10-bit grids + 10 12-bit grids + 7 CFL targets + 6 P3-8z target grids), 31 unchanged (28 strict controls + 1 unchanged grid + 2 targets)), P3-9a adds keyframe TX_MODE_SELECT bitstream plumbing and depth-0 transform emission on the 8-bit generic keyframe grid (tx_size/txfm_partition CDF families in EcFrameContext, kfTxSizeContext/setKfTxfmCtxs/writeKfTxSize/readKfTxSize, frame-header tx_mode from frame.txModeSelect, per-leaf depth-0 TX_64X64/TX_16X16/TX_8X8 symbol and transform context; no search or decision change, recon/coeffs/eobs byte-identical old vs new on all probe cases; probe_p3_9a.py 79 cases plus 12 determinism re-checks PROBE_OK with both decoders == recon; 61 8-bit lossy grid streams changed, 18 controls byte-identical; nine committed 8-bit lossy grid artifacts re-baselined 2,085->2,086, 4,107->4,108, 6,128->6,130, 9,043->9,044, 716->717, 6,802->6,804, 218,892->218,900, 4,201->4,203, 8,513->8,516 B with recon raws unchanged), P3-9b adds the 64x64 keyframe leaf luma transform-depth search on the 8-bit generic keyframe grid (depth 0 TX_64X64, depth 1 four TX_32X32 DCT_DCT TUs, depth 2 sixteen TX_16X16 TUs with per-TU DTT4_IDTX TXT; per-TU prediction from earlier TUs' recon with block-level above/left neighbour modes for the intra edge filter; tx_size symbol bits in RDCOST; prev_depth_coeff_exit_th=1; partial edge leaves stay depth 0; luma coeffsY stride 4096 per leaf; luma mode fixed from the depth-0 search - named heuristic; probe_p3_9b.py 88 cases plus 15 determinism re-checks PROBE_OK with both decoders == recon; 57 8-bit lossy grid streams changed, all 57 with lower luma SSE and 0 regressed; 31 controls byte-identical; nine committed 8-bit lossy grid OBU+recon pairs re-baselined: grid_128x64 2,086->2,937 B, grid_128x128 4,108->5,617 B, grid_192x128 6,130->8,068 B, grid_176x168 9,044->10,635 B, grid_128x64_mono 717->1,569 B, keyframe_176x144 6,804->8,351 B, keyframe_1280x720 218,900->263,710 B, 128x128_tiles2 4,203->6,193 B, 256x128_tiles4 8,516->11,403 B; recon raws changed with unchanged lengths), P3-9c adds the 16x16/8x8 keyframe leaf luma transform-depth search on the 8-bit generic keyframe grid (16x16: depth 0 TX_16X16, depth 1 four TX_8X8 TUs, depth 2 sixteen TX_4X4 TUs; 8x8: depth 0 TX_8X8, depth 1 four TX_4X4 TUs; per-TU DTT4_IDTX TXT including the new TX_4X4 arm; libaom has_tr/has_bl 16x16 and 8x8 availability tables; per-TU prediction from earlier TUs' recon with block-level above/left neighbour modes; tx_size symbol bits in RDCOST with cat 1 for 16x16 and 0 for 8x8; prev_depth_coeff_exit_th=1; luma mode fixed from the depth-0 search - named heuristic; probe_p3_9c.py 118 cases plus 18 determinism re-checks PROBE_OK with both decoders == recon; 48 8-bit lossy grid streams changed, all 48 with lower luma SSE and 0 regressed; 70 controls byte-identical; two committed 8-bit lossy keyframe OBU+recon pairs re-baselined: keyframe_176x144 8,351->8,175 B, keyframe_1280x720 263,710->262,453 B; recon raws changed with unchanged lengths; every other committed artifact byte-identical), P3-8k extends independent chroma UV mode search to the 8-bit 4:2:0 keyframe 64x64 lossy leaves (32x32 chroma block, TX_32X32, cfl_allowed 0, tile-limited top-right chroma count) and re-baselines seven committed 4:2:0 grid pairs (grid_128x128 4,206 -> 4,107 B, grid_192x128 6,289 -> 6,128 B, grid_176x168 9,488 -> 9,043 B, keyframe_176x144 6,936 -> 6,802 B, keyframe_1280x720 230,366 -> 218,908 B, 128x128_tiles2 4,289 -> 4,201 B, 256x128_tiles4 8,512 -> 8,513 B; grid_128x64 byte-identical old vs new; probe_p3_8k.py 31 cases plus 2 determinism re-checks PROBE_OK with both decoders == recon), P3-8j extends independent chroma UV mode search to the 8-bit 4:2:0 keyframe 16x16 lossy leaves (named re-baseline of keyframe_176x144 and keyframe_1280x720; probe_p3_8j.py 25 cases plus 2 determinism re-checks PROBE_OK), P3-8i adds independent chroma UV mode search on the 8-bit 4:2:0 keyframe 8x8 lossy leaves (no committed artifact changed; probe_p3_8i.py 16 cases plus 2 determinism re-checks PROBE_OK with both decoders == recon), P3-8h extends filter-intra mode search to the HBD (10/12-bit) keyframe 8x8/16x16 lossy luma leaves (no committed artifact changed; probe_p3_8h.py 27 cases plus 2 determinism re-checks PROBE_OK), P3-8g adds filter-intra mode search on the 8-bit keyframe 8x8/16x16 lossy luma leaves and fixes the fimodeToIntradir[4] mapping (no committed artifact changed; probe_p3_8g.py 24 cases plus 2 determinism re-checks PROBE_OK), P3-8f changes the 8-bit keyframe streams with 64x64 leaves and re-baselines nine committed OBU+recon pairs (grid_128x64 2,153 -> 2,085 B, grid_128x128 4,269 -> 4,206 B, grid_192x128 6,443 -> 6,289 B, grid_176x168 9,594 -> 9,488 B, grid_128x64_mono 785 -> 716 B, keyframe_176x144 7,120 -> 7,010 B, keyframe_1280x720 239,449 -> 230,706 B, 128x128_tiles2 4,278 -> 4,289 B, 256x128_tiles4 8,643 -> 8,512 B; the 64x64 F0 4-frame pair is unchanged), P3-8e changes the HBD keyframe streams with 64x64 leaves and re-baselines the single committed HBD artifact (128x128 4:2:0 10-bit q100: structural_keyframe_10bit_128.obu 2,973 -> 2,898 B), P3-8d changes the HBD keyframe streams with 16x16 leaves (no committed artifact changed), P3-8c changes the HBD keyframe streams with 8x8 leaves (no committed artifact changed), P3-8b changes the 8-bit keyframe streams with 16x16 leaves (176x144 and 1280x720 re-baselined), while P3-8a changes the 8-bit keyframe streams with 8x8 leaves (dimension residues 8/24 mod 64; mode and angle-delta symbols, remaining bits), and
The snapshot below records HEAD 1b80bc0.
Multi-tile restoration is wired for low-delay P and for explicit multi-tile keyframe/all-intra grids.
This record lists the measured state at HEAD
`1b80bc0f53f95527df07392a910746e8c9586986` (2026-12-29).

## Verified results

| Check | Result |
|---|---|
| Full Release CTest | 25/25 passed, 232.96 s (`ctest_release_cli_tiles.log`) |
| Full Debug ASan CTest | 25/25 passed, 848.85 s (`ctest_asan_nonpow2.log`, at production-equivalent code; subsequent CLI tile change passed acceptance under ASan 2/2) |
| Byte-safe GATE | 920,796 bytes / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`, equal to expected_primitives.txt |
| FATE full run | PASS 32 / FAIL 0; timestamp probes 2/2; CUDA-frame probes 16/16; reference comparisons 96/96 |
| TD0 ladder | rungs a-g PASS byte-exact; `FIRST DIVERGENT RUNG: none` |
| `av1_cli_tests` | 53/53 cases, 949,171/949,171 assertions |
| `av1_l6_pipeline_tests` | 573/573 cases, 1,236,880/1,236,880 assertions |
| `av1_l8_bitstream_tests` | 68/68 cases, 11,585/11,585 assertions |
| FFmpeg acceptance | Release 2/2 passed; Debug ASan 2/2 passed |

## Supported surfaces implemented and measured

### 8-bit keyframes

- Generic keyframe grid geometry: 8-bit 4:2:0 and monochrome, width/height multiples of 8 up to 4096,
  with 64x64 leaves and partial-edge 16x16 leaves.
- All 28 accepted residue classes are covered by the exhaustive predicate test, the l6 walk tests,
  the C ABI test, and CLI+FFmpeg decode (minimum and multi-SB representative per class).
- Lossless keyframes on the generic grid, including partial-edge leaves (16x16/40x48/48x48/176x144 and mono).
- Multi-tile keyframes (single-frame and all-intra multi-frame).
- Multi-tile and all-intra multi-frame keyframes with deblock, CDEF, and the full deblock -> CDEF -> restoration chain (8-bit 4:2:0 or monochrome; low-delay P remains refused for deblock/CDEF).
- Lossless multi-tile keyframes (single-frame and all-intra multi-frame).
- 8-bit low-delay P:
  - qp 0..255 (q0 = lossless),
  - any positive frame rate,
  - explicit level 0..63 and SPS max within single-tile limits,
  - 64x64 tile grids up to 128 tiles, including non-power-of-two SB counts such as 192x128,
  - 4:2:0 and monochrome,
  - lossless low-delay P,
  - restoration, including multi-tile 64x64 grids (2026-12-30),
  - deblock, CDEF and the full deblock -> CDEF -> restoration chain, including multi-tile grids (2026-12-30).

### 10-bit keyframes

- Generic keyframe grid geometry, 4:2:0 and monochrome.
- Lossless and lossy 10-bit keyframes.
- Partial-edge 16x16 HBD leaves.
- Multi-tile 10-bit keyframes (single-frame and all-intra multi-frame).
- 10-bit lossless multi-tile keyframes.
- 10-bit restoration on single-frame and all-intra multi-frame keyframes, single-tile and multi-tile, 4:2:0 and monochrome (CDEF-4d R4b-5, 2026-12-30).
- 10-bit deblock, CDEF and the full deblock -> CDEF -> restoration chain on single-frame and all-intra multi-frame keyframes, single-tile and multi-tile, 4:2:0 and monochrome (CDEF-4d R4b-9, 2026-12-30).

### 10-bit low-delay P

- 64x64 tile grids up to 128 tiles, 4:2:0 and monochrome; P mode/MV decision uses
  8-bit downshifted planes (full HBD full-RD decision remains open).
- deblock, CDEF and the full deblock -> CDEF -> restoration chain, single-tile
  and multi-tile, including 2 to 8 frame sessions (CDEF-4d R4b-10, 2026-12-30).
  Lossless frames accept these flags and bypass the filters (CDEF-4d R4b-11,
  2026-12-30).

### 8-bit 4:4:4 keyframes

- 64x64, 128x128, 192x128 and 256x128 single-frame, and 128x128 2-frame
  all-intra multi-frame; single-tile and multi-tile (2x1/2x2), width/height
  multiples of 64.
- HIGH profile (profile 1), subsampling 0/0, C444 y4m input, full-size U/V
  planes and recon output.
- Lossless: 4x4 WHT TUs with chroma block size equal to luma (4:4:4 slice 1,
  2026-12-30); decoders match the exact source bytes, including a lossless run
  with the (bypassed) filter flags.
- Lossy qp 1..255: 64x64 chroma blocks coded as four TX_32X32 DCT_DCT TUs per
  plane with per-TU DC prediction from the current reconstruction (4:4:4
  slice 2, 2026-12-30); FFmpeg/libdav1d and libaom-av1 decode to encoder recon.
- Multi-tile keyframes: `encodeFrameKeyframeTilesQ` gained a trailing
  chroma444 option and `encodeKeyframeTilesGrid` uses full-size chroma planes
  and 4x1024 chroma coefficient slots per leaf; lossless and lossy multi-tile
  4:4:4 decode to source/recon with both decoders (4:4:4 slice 3, 2026-12-30).

### 10-bit 4:4:4 lossless keyframes

- 64x64, 128x128 (1 and 2 frames), 192x128 and 256x128 single-frame; single-tile
  lossless keyframes at width/height multiples of 64; all-intra multi-frame
  reuses the same single-tile HBD walk.
- HIGH profile (profile 1) 10-bit SPS, subsampling 0/0, C444p10 y4m input
  (2 bytes/sample little-endian, full-size U/V planes), full-size U/V recon
  output (4:4:4 slice 4, 2026-12-30).
- `encodeFrameKeyframeGridHbd10Q` gained a trailing `chroma444` flag: for 4:4:4
  the guard requires non-monochrome lossless 64-multiple frames, cw/ch become
  width/height and the leaf64 lossless chroma walk emits 4x4 WHT TUs over the
  full-size U/V planes with BLOCK_64X64 chroma blocks; `encodeKeyframeTileGrid10`
  sizes/loads/recons full-size chroma and passes the flag; `validateStream`
  admits HIGH-profile 10-bit 4:4:4; CLI default strides for 10-bit 4:4:4 are
  width*2 bytes for U/V.
- Refused for now: 10-bit 4:4:4 lossy and multi-tile keyframes, all 4:4:4
  low-delay P, and 4:4:4 in-loop filters on 8-bit lossy frames.
- External probe over 5 lossless cases (64x64 1f, 128x128 1f, 128x128 2f,
  192x128 1f, 256x128 1f): FFmpeg/libdav1d and libaom-av1 decode raw yuv444p10le
  equal to encoder recon, and recon equals the source.

### 10-bit 4:4:4 lossy keyframes

- 64x64, 128x128 (1 and 2 frames, q100 and q50), 192x128 and 256x128
  single-frame; single-tile lossy keyframes at width/height multiples of 64;
  all-intra multi-frame reuses the same single-tile HBD walk.
- Each 64x64 chroma block is a DC_PRED block at luma coordinates coded as four
  TX_32X32 DCT_DCT TUs per plane with per-TU DC prediction from the current
  reconstruction in raster order (Checkpoint 1 4:4:4 slice 5, 2026-12-30); the
  HBD walk writes BLOCK_64X64 chroma blocks and full-size U/V recon.
- Refused for now: 10-bit 4:4:4 multi-tile keyframes, all 4:4:4 low-delay P and
  4:4:4 in-loop filters on lossy frames (8-bit and 10-bit).
- External probe over 6 lossy cases (64x64 1f q100, 128x128 1f q100/q50,
  128x128 2f q100, 192x128 1f q100, 256x128 1f q100; recon_diff 10,922 / 44,677 /
  43,830 / 89,455 / 67,892 / 90,479 bytes): recon differs from source and
  FFmpeg/libdav1d and libaom-av1 decode raw yuv444p10le equal to encoder recon.

### 10-bit 4:4:4 multi-tile keyframes

- 128x128 1f 2x1, 128x128 2f 2x2, 192x128 1f 2x1 and 256x128 2f 2x2;
  explicit-tile lossless and lossy keyframes at width/height multiples of 64
  (single-frame and all-intra multi-frame).
- `encodeKeyframeTilesGrid10` derives full-size chroma geometry for 4:4:4
  (cw/ch = W/H), copies full-size source tiles and writes full-size recon
  tiles, sizes per-tile U/V buffers to the tile dimensions, and passes the
  trailing `chroma444` flag to every per-tile HBD walk (Checkpoint 1 4:4:4
  slice 6, 2026-12-30). The create refusal for 10-bit 4:4:4 multi-tile was
  removed; 4:4:4 in-loop filters remain refused for lossy frames (8-bit and
  10-bit), so multi-tile 4:4:4 runs the unfiltered keyframe paths only.
- External probe over 8 multi-tile cases (lossless and qp100 for 128x128 1f
  2x1, 128x128 2f 2x2, 192x128 1f 2x1, 256x128 2f 2x2): all enc/dec exit 0;
  lossless recon equals source (recon_diff=0); lossy recon differs from source
  (44,684 / 89,581 / 67,869 / 181,406 bytes); FFmpeg/libdav1d and libaom-av1
  decode raw yuv444p10le equal to encoder recon.

### 4:4:4 deblock (8-bit and 10-bit keyframes)

- Lossy 8-bit and 10-bit 4:4:4 keyframes with `--deblock`: 64x64 1f q200,
  128x128 2f 2x1 q100 and 192x128 1f 2x1 q100 (8-bit); 64x64 1f q100, 128x128
  2f 2x1 q100 and 192x128 1f 2x1 q100 (10-bit). Single-tile, multi-tile,
  single-frame and all-intra multi-frame.
- l10 driver: `DeblockContext` gained `chromaSubsamplingX/Y` (default 1/1,
  keeping every 4:2:0 path unchanged); `loopFilterSb` builds the chroma plane
  geometry from it and `setupDstPlanes` derives chroma dims/strides from the
  plane subsampling. With 0/0 subsampling the existing chroma tx-size
  (TX_32X32 inside a 64x64 block) and PU-edge logic filters the internal 32px
  chroma edges as well as the coding-block edges, matching the 4:4:4 chroma
  transforms emitted by slices 2/5.
- `applyDeblockToRecon8/10` gained a trailing `chroma444` flag (cStride must be
  at least the full chroma width, ctx subsampling 0/0); `deblockEncRecon` and
  `keyframeDeblock10` size and copy full-size chroma scratch for 4:4:4.
- Create now refuses only CDEF/restoration on 4:4:4 lossy frames ("4:4:4
  CDEF/restoration are not wired yet (deblock only; lossless frames bypass the
  flags)"); `--deblock` is accepted for 8-bit and 10-bit 4:4:4 keyframes.
- External probe over 6 deblock cases: all encode/decode exit 0, stream and
  recon differ from the unfiltered baseline, and FFmpeg/libdav1d and libaom-av1
  decode to encoder recon (recon_diff vs baseline: 8-bit 82 / 64 / 50 bytes;
  10-bit 453 / 4,969 / 3,669 bytes).

### 4:4:4 CDEF (8-bit and 10-bit keyframes)

- Lossy 8-bit and 10-bit 4:4:4 keyframes with `--cdef` and with the
  `--deblock --cdef` chain: 64x64 1f q100, 128x128 2f 2x1 q100 and 192x128 1f
  2x1 q100 for both bit depths, plus the chain on 128x128 2f 2x1 q100.
- `CdefFrameCtx` gained trailing `chromaSubsamplingX/Y` (default 1/1);
  `cdefFrame` derives xdec/ydec from the context for chroma planes. In the
  8-bit `cdefFilterFbLbd` dispatch, xdec=ydec=0 with pli!=0 (4:4:4 chroma)
  now calls `cdefFilterFbLbdImpl` directly with BLOCK_8X8, isLuma=0 and pli=1:
  chroma strength/damping semantics (no luma var adjustment, damping -1) with
  the luma-derived 8x8 direction reused, matching libaom
  `av1_cdef_filter_fb`; the pinned SVT enc_cdef.c hardcodes 4:2:0. The 16-bit
  `cdefFilterFb` already handled xdec=ydec=0 with pli=1.
- `applyCdefToRecon8/10` gained a trailing `bool chroma444 = false`: cStride
  must be at least the full chroma width, padded/scratch chroma uses the
  full-size dims and stride, and the context subsampling becomes 0/0. The l20
  `cdefApplyEnc` and `keyframeCdef10` glue pass the full-size chroma stride
  and flag.
- Create now refuses only restoration on 4:4:4 lossy frames ("4:4:4
  restoration is not wired yet (deblock/CDEF only; lossless frames bypass the
  flags)"); `--cdef` and `--deblock --cdef` are accepted for 8-bit and 10-bit
  4:4:4 keyframes.
- External probe over 8 CDEF/chain cases: all encode/decode exit 0, stream and
  recon differ from the unfiltered baseline, and FFmpeg/libdav1d and libaom-av1
  decode to encoder recon (recon_diff vs baseline: 8-bit 852 / 7,279 / 5,467
  and chain 7,326 bytes; 10-bit 781 / 20,597 / 20,549 and chain 23,971 bytes).

### 4:4:4 restoration (8-bit and 10-bit keyframes)

- Lossy 8-bit and 10-bit 4:4:4 keyframes with `--restoration` (64x64 1f q100,
  128x128 2f 2x1 q100, 192x128 1f 2x1 q100) and with the full
  `--deblock --cdef --restoration` chain (128x128 2f 2x1 q100), for both bit
  depths.
- `restorationDriveFrame` and `restorationDriveFrameHighbd` gained a trailing
  `chroma444` flag: chroma dims become full-size, the `RestCm`/`SaverCm`
  subsampling flags become 0/0, and Highbd forwards the flag to its 8-bit
  search drive. The l20 keyframe glue (8-bit single/multi-tile and 10-bit
  single/multi-tile) passes full-size chroma strides and the flag to the
  drive and sets SaverCm subsampling 0/0; the 8-bit single-tile pass-1 walk
  and multi-tile pass-2 tile walk now carry chroma444 as well.
- Frame header (AV1 spec 5.9.20 / libaom decodeframe.c read_restoration_mode):
  the chroma restoration unit-size bit is written only when
  min(subsampling_x, subsampling_y) != 0; for 4:4:4 the decoder derives the
  chroma unit size from the luma unit size without reading a bit. The first
  probe run caught this: libdav1d rejected the 4:4:4 restoration streams
  with `zero_bit out of range: 1, but must be in [0,0]` in av1_frame_merge;
  gating the bit on chroma subsampling fixed all cases. The l7 restoration
  header fixture `c2Pcs` now declares 4:2:0 subsampling explicitly and the
  `encodeRestorationMode type grid + unit bits vs oracle` test gained a 4:4:4
  case asserting 7 bits (no chroma unit-size bit); full
  `av1_l7_entropy_tests` 155/155 cases, 108,960 assertions.
- Create now refuses only low-delay P on 4:4:4 frames; deblock, CDEF and
  restoration are all accepted for lossy 4:4:4 keyframes (lossless frames
  keep the bypass).
- External probe over 8 restoration/full-chain cases: all encode/decode exit
  0, stream and recon differ from the unfiltered baseline, and
  FFmpeg/libdav1d and libaom-av1 decode to encoder recon (recon_diff vs
  baseline: 8-bit restoration 1,722 / 2,863 / 1,247 and full chain 9,997
  bytes; 10-bit restoration 4,113 / 6,432 / 3,616 and full chain 27,455
  bytes).

### 8-bit 4:4:4 partial-edge keyframes (single-tile)

- Generic keyframe-grid geometries: 176x144 (partial-edge 16x16 leaves),
  40x48 (clipped 64x64 leaf) and 16x16 (single 16x16 leaf), lossless and
  qp100 lossy; single-tile.
- `encodeKeyframeGridLeaf16` gained 4:4:4 branches: lossless full-size 4x4 WHT
  chroma TUs over 16x16 with BLOCK_16X16 chroma blocks; lossy a 16x16 DC_PRED
  chroma block at luma coordinates coded as one TX_16X16 DCT_DCT TU per plane
  (AV1 chroma max tx for a 16x16 4:4:4 block is TX_16X16).
- `encodeFrameKeyframeGridQ` now restricts chroma444 only against monochrome,
  allowing the generic keyframe-grid geometry instead of requiring 64-multiple
  dims. Create accepts 8-bit 4:4:4 on the generic grid; 10-bit 4:4:4 still
  requires 64-multiple dims ("10-bit 4:4:4 keyframes require width/height
  multiples of 64"), multi-tile still requires 64-multiple dims, and partial-edge
  4:4:4 is unfiltered: deblock is refused explicitly ("4:4:4 deblock requires
  width/height multiples of 64 (partial-edge 4:4:4 is unfiltered for now)"),
  CDEF/restoration keep their existing 64-multiple refusals.
- External probe over 6 partial-edge cases (176x144, 40x48, 16x16; lossless and
  qp100): lossless recon == source and both decoders match; lossy recon differs
  from source (68,579 / 5,168 / 656 bytes) and FFmpeg/libdav1d and libaom-av1
  decode to encoder recon.

### 10-bit 4:4:4 partial-edge keyframes (single-tile)

- Generic keyframe-grid geometries: 176x144 (partial-edge 16x16 leaves),
  40x48 (clipped 64x64 leaf) and 16x16 (single 16x16 leaf), lossless and
  qp100 lossy; single-tile.
- The HBD leaf16 gained 4:4:4 branches: lossless full-size 4x4 WHT chroma TUs
  over 16x16 with BLOCK_16X16 chroma blocks; lossy a 16x16 DC_PRED chroma block
  at luma coordinates coded as one TX_16X16 HBD DCT_DCT TU per plane
  (highbdFwdTxfmHb, quantizeFpHb logScale 0, writeBlockCoeffs TX_16X16 /
  BLOCK_16X16, invTxfm2dAddHb TX_16X16).
- `encodeFrameKeyframeGridHbd10Q` now restricts chroma444 only against
  monochrome, allowing the generic keyframe-grid geometry; create accepts
  10-bit 4:4:4 single-tile keyframes on that grid. Multi-tile still requires
  64-multiple dims and partial-edge 4:4:4 remains unfiltered: deblock is
  refused explicitly, CDEF/restoration keep their 64-multiple refusals.
- External probe over 6 partial-edge cases (176x144, 40x48, 16x16; lossless and
  qp100, decoded as yuv444p10le by FFmpeg/libdav1d and libaom-av1): lossless
  recon == source and both decoders match; lossy recon differs from source
  (69,671 / 5,368 / 698 bytes) and both decoders match encoder recon.

### 4:4:4 deblock on partial-edge keyframes

- Lossy 8-bit and 10-bit 4:4:4 keyframes with `--deblock` on the generic
  keyframe-grid geometry: 176x144 q100, 40x48 (8-bit at q200 for a non-zero
  chroma level; 10-bit at q100) and 16x16 (no deblockable edge; decode still
  matches recon).
- The explicit partial-edge 4:4:4 deblock create refusal was removed. The
  existing deblock driver already models generic mi grids (keyframeTreeMiBsize)
  and per-plane chroma subsampling (chromaSubsamplingX/Y 0/0 for 4:4:4), and
  the l20 deblock glue uses full-size chroma scratch for 4:4:4, so the generic
  grid now filters SB and transform edges without further driver changes.
- CDEF and restoration remain restricted to 64-multiple dimensions (their
  uniform 64x64 apply paths are a general partial-edge follow-up for every
  chroma format).
- External probe over 6 deblock cases (8-bit 176x144 q100, 40x48 q200, 16x16
  q100; 10-bit same at q100): all encode/decode exit 0; recon differs from the
  unfiltered baseline where edges exist (diff vs baseline: 137 / 181 and 5,431
  / 312 bytes; 0 for the 16x16 single-leaf frame) and FFmpeg/libdav1d and
  libaom-av1 decode raw yuv444p/yuv444p10le to encoder recon.

### 8-bit 4:2:2 lossless keyframes (single-tile)

- 64x64 1f, 128x128 1f and 2f, 192x128 1f; C422 y4m input at width/height
  multiples of 64; single-tile, single-frame and all-intra multi-frame.
- PROFESSIONAL profile (2), subsampling 1/0 (the pinned SVT SPS writer
  derives 1/0 for profile 2 non-12-bit); C422 y4m parsed as chroma=3 and time
  the chroma plane size (w/2)*h.
- 8-bit keyframe grid walk: `KeyframeGridCtx` gained `chroma422`; cw=W/2,
  ch=H; the lossless leaf64 chroma walk uses full-height chroma (uvY=py,
  uvH=vh, tileY0 full) and BLOCK_32X64 chroma blocks with 4x4 WHT TUs. 4:2:2 is
  accepted only for lossless 64-multiple single-tile keyframes; 10-bit, lossy,
  multi-tile and non-64-multiple 4:2:2 are refused at create.
- Full CLI initially crashed in `P4-9: lossless multi-tile all-intra
  multi-frame reconstructs exactly` (SIGSEGV): `KeyframeGridCtx::chroma422` was
  left uninitialized in the multi-tile walk. Fixed by default-initializing
  `chroma444`/`chroma422` in the struct and setting `g.chroma422 = 0` in
  `encodeFrameKeyframeTilesQ`.
- External probe over 4 lossless cases (64x64 1f, 128x128 1f, 128x128 2f,
  192x128 1f): recon_diff=0 and FFmpeg/libdav1d and libaom-av1 decode raw
  yuv422p equal to recon/source.

### 10-bit 4:2:2 lossless keyframes (single-tile)

- 64x64 1f, 128x128 1f and 2f, 192x128 1f; C422p10 y4m input at width/height
  multiples of 64; single-tile, single-frame and all-intra multi-frame.
- PROFESSIONAL profile (2) with 10-bit (the SPS writer emits the profile-2
  10-bit depth bits and derives subsampling 1/0); C422p10 parsed as chroma=3
  with 2-byte little-endian samples and chroma plane (w/2)*h*2 bytes.
- The HBD keyframe walk `encodeFrameKeyframeGridHbd10Q` gained a trailing
  `chroma422` flag: cw=W/2, ch=H; the lossless leaf64 chroma walk uses
  full-height chroma and BLOCK_32X64 chroma blocks with HBD 4x4 WHT TUs. 4:2:2
  remains lossless 64-multiple single-tile only; lossy, multi-tile and non-64
  are refused at create.
- External probe over 4 lossless cases (64x64 1f, 128x128 1f, 128x128 2f,
  192x128 1f): recon_diff=0 and FFmpeg/libdav1d and libaom-av1 decode raw
  yuv422p10le equal to recon/source.

### 8-bit and 10-bit 4:2:2 lossless multi-tile keyframes

- 128x128 2f 2x1, 192x128 1f 2x1 and 256x128 2f 2x2 for both bit depths;
  explicit-tile lossless keyframes at width/height multiples of 64
  (single-frame and all-intra multi-frame).
- `encodeFrameKeyframeTilesQ` gained a trailing `chroma422` flag: guard
  requires non-monochrome lossless 64-multiple frames; cw=W/2, ch=H; the
  per-tile 64x64 leaf lossless chroma branch from slices 1-2 runs with
  g.chroma422 set. The 8-bit `encodeKeyframeTilesGrid` derives cw/ch and
  passes the flag; the 10-bit `encodeKeyframeTilesGrid10` derives cw/ch and
  per-tile tcw/tch, copies full-height chroma tiles and writes full-height
  chroma recon, and passes the flag to every per-tile HBD walk.
- Create no longer refuses multi-tile 4:2:2; lossy and low-delay P 4:2:2
  remain refused.
- External probe over 6 multi-tile cases (8-bit and 10-bit for 128x128 2f 2x1,
  192x128 1f 2x1, 256x128 2f 2x2): recon_diff=0 and FFmpeg/libdav1d and
  libaom-av1 decode raw yuv422p/yuv422p10le equal to recon/source.

## Remaining gaps against the owner's Checkpoint 1/FFmpeg scope

1. **10-bit low-delay P**: supported on 64x64 tile grids up to 128 tiles (multi-tile), with deblock, CDEF and restoration (CDEF-4d R4b-10); P mode/MV decision uses 8-bit downshifted planes, and full HBD full-RD decision remains open.
2. **Restoration coverage**: single/multi-tile keyframes (single-frame and all-intra), all-intra
   multi-frame, low-delay P and monochrome restoration are wired; 8-bit and 10-bit keyframes
   and low-delay P are supported (CDEF-4d R4b-3/R4b-4/R4b-5/R4b-6, 2026-12-30); lossless
   frames accept the flags and bypass restoration (CDEF-4d R4b-11, 2026-12-30).
3. **Non-4:2:0 formats**: 8-bit and 10-bit 4:4:4 lossless and lossy keyframes
   at 64-multiple dimensions are supported, single-tile and multi-tile, with
   deblock, CDEF and restoration wired for lossy 4:4:4 keyframes; both bit
   depths additionally cover the generic partial-edge keyframe grid, with
   deblock, CDEF and restoration wired there (Checkpoint 1 4:4:4 slices 1-12,
   partial-edge CDEF slice and partial-edge restoration slice, 2026-12-30);
   partial-edge CDEF and restoration also cover 8/10-bit 4:2:0 keyframes. 8-bit and 10-bit 4:2:2 lossless keyframes are supported
   as single-tile frames on the generic partial-edge keyframe grid (BLOCK_8X16
   lossless chroma) and as single/multi-tile frames at 64-multiple dimensions;
   8-bit and 10-bit 4:2:2 lossy keyframes (single-tile on the generic
   grid; multi-tile and single/all-intra multi-frame at 64-multiple dims)
   are supported: a 64x64 luma leaf maps to a 32x64 chroma block coded as
   two TX_32X32 chroma TUs, and a 16x16 partial-edge leaf maps to an 8x16
   chroma block coded as one TX_8X16 chroma TU. Deblock, CDEF and restoration
   are wired on both the 64-multiple and partial-edge grids, and multi-tile
   keyframes cover the generic partial-edge grid (the last tile column/row
   is clamped to the frame edge) (4:2:2 slices 1-10, partial-edge restoration
   slice and partial-edge multi-tile slice, 2026-12-30); lossless
   keyframes accept 8x8 partial-edge leaves at every multiple-of-8 dimension
   (residues 8 or 24 mod 64) for both bit depths and all three chroma formats,
   single-tile and multi-tile (lossless 8x8-leaf slice, 2026-12-30); lossy
   keyframes use TX_8X8 luma and TX_4X4/TX_8X8/TX_4X8 chroma on the same 8x8
   leaves, with the forced mi-grid emitting BLOCK_8X8 and the full loop-filter
   chain wired (8x8 lossy-leaf slice, 2026-12-30); 8-bit lossless low-delay P
   covers 4:4:4 and 4:2:2 with zero-MV LAST prediction, forced inter leaf
   symbols and 4x4 WHT residual TUs, single/multi-tile with carried CDFs (low-delay
   lossless chroma slice, 2026-12-30); 8-bit lossy 4:4:4/4:2:2 low-delay P uses the
   same zero-MV prediction with TX_64X64 luma / TX_32X32 chroma TUs and the full loop-
   filter chain (low-delay lossy chroma slice, 2026-12-30); 10-bit 4:4:4/4:2:2
   low-delay P uses the HBD zero-MV leaf with HBD WHT4x4 residual (lossless)
   or HBD TX_64X64/TX_32X32 residual (lossy) and the full filter chain
   (low-delay HBD chroma slice, 2026-12-30); 12-bit 4:4:4 and 4:2:2
   keyframes cover the generic grid lossless and lossy, single/multi-tile
   (12-bit keyframe slice, 2026-12-30), with 12-bit in-loop filters and
   12-bit low-delay P refused; the full HBD low-delay P decision for
   4:2:0/mono remains open.
4. **Complete every-size/all-bit-depth proof**: finite test coverage is broad but
still not a complete matrix over all dimensions, bit depths, tools, and
session combinations.
5. **Held by owner**: Candidate B and B3 zero-copy device-buffer CUDA ABI / GPU
encode are not authorized and not started.

## Relevant verification logs

- `build/n2_ref_probe/cli_full_after_cli_tiles.log`
- `build/n2_ref_probe/l6_after_tile_update.log`
- `build/n2_ref_probe/l8_after_tile_update.log`
- `build/n2_ref_probe/ctest_release_cli_tiles.log`
- `build/n2_ref_probe/ctest_asan_nonpow2.log`
- `build/n2_ref_probe/fate_b5_full_2026_12_29.log`
- `build/n2_ref_probe/td0_ladder_final_2026_12_29.log`
- `build/n2_ref_probe/ctest_release_kf_mt_rest.log`
- `build/n2_ref_probe/cli_after_kf_mt_rest.log`
- `build/n2_ref_probe/probe_kf_mt_rest.py`
- `build/n2_ref_probe/probe_kf_mt_rest_multiframe.py`
- `build/n2_ref_probe/probe_mono_rest.py`
- `build/n2_ref_probe/mono_rest_green2.log`
- `build/n2_ref_probe/cli_after_mono_rest.log`
- `build/n2_ref_probe/ctest_release_mono_rest.log`
- `build/n2_ref_probe/ctest_asan_mono_rest.log`
- `build/n2_ref_probe/probe_rest_long.py`
- `build/n2_ref_probe/probe_mt_filters.py`
- `build/n2_ref_probe/cli_after_mt_filters.log`
- `build/n2_ref_probe/ctest_release_mt_filters.log`
- `build/n2_ref_probe/ctest_asan_mt_filters.log`
- `build/n2_ref_probe/probe_hbd_rest.py`
- `build/n2_ref_probe/cli_after_hbd_rest.log`
- `build/n2_ref_probe/ctest_release_hbd_rest.log`
- `build/n2_ref_probe/ctest_asan_hbd_rest.log`
- `build/n2_ref_probe/cli_after_hbd_ldp_rest.log`
- `build/n2_ref_probe/ctest_release_hbd_ldp_rest.log`
- `build/n2_ref_probe/ctest_asan_hbd_ldp_rest.log`
- `build/n2_ref_probe/probe_mono_filters.py`
- `build/n2_ref_probe/cli_after_mono_cdef.log`
- `build/n2_ref_probe/ctest_release_mono_cdef.log`
- `build/n2_ref_probe/ctest_asan_mono_cdef.log`
- `build/n2_ref_probe/probe_ldp_filters.py`
- `build/n2_ref_probe/cli_after_ldp_filters.log`
- `build/n2_ref_probe/ctest_release_ldp_filters.log`
- `build/n2_ref_probe/ctest_asan_ldp_filters.log`
- `build/n2_ref_probe/probe_hbd_filters.py`
- `build/n2_ref_probe/cli_after_hbd_filters2.log`
- `build/n2_ref_probe/ctest_release_hbd_filters2.log`
- `build/n2_ref_probe/ctest_asan_hbd_filters.log`
- `build/n2_ref_probe/fate_hbd_filters.log`
- `build/n2_ref_probe/ffmpeg_acceptance_hbd_ldp_rest.log`
- `build/n2_ref_probe/ctest_release_10b_mt.log`
- `build/n2_ref_probe/ctest_asan_10b_mt.log`
- `build/n2_ref_probe/cli_full_after_10b_mt.log`
- `build/n2_ref_probe/ffmpeg_acceptance_10b_mt2.log`
- `build/n2_ref_probe/probe_hbd_ldp_filters.py`
- `build/n2_ref_probe/probe_hbd_ldp_filters.log`
- `build/n2_ref_probe/cli_after_hbd_ldp_filters.log`
- `build/n2_ref_probe/ctest_release_hbd_ldp_filters.log`
- `build/n2_ref_probe/ctest_asan_hbd_ldp_filters.log`
- `build/n2_ref_probe/fate_hbd_ldp_filters.log`
- `build/n2_ref_probe/probe_lossless_filters.py`
- `build/n2_ref_probe/probe_lossless_filters.log`
- `build/n2_ref_probe/cli_after_lossless_filters.log`
- `build/n2_ref_probe/ctest_release_lossless_filters.log`
- `build/n2_ref_probe/ctest_asan_lossless_filters.log`
- `build/n2_ref_probe/fate_lossless_filters.log`
- `build/n2_ref_probe/probe_444_lossless.py`
- `build/n2_ref_probe/probe_444_lossless.log`
- `build/n2_ref_probe/cli_after_444_lossless.log`
- `build/n2_ref_probe/ctest_release_444_lossless.log`
- `build/n2_ref_probe/ctest_asan_444_lossless.log`
- `build/n2_ref_probe/fate_444_lossless.log`
- `build/n2_ref_probe/probe_444_lossy.py`
- `build/n2_ref_probe/probe_444_lossy.log`
- `build/n2_ref_probe/cli_after_444_lossy.log`
- `build/n2_ref_probe/ctest_release_444_lossy.log`
- `build/n2_ref_probe/ctest_asan_444_lossy.log`
- `build/n2_ref_probe/fate_444_lossy.log`
- `build/n2_ref_probe/probe_444_mt.py`
- `build/n2_ref_probe/probe_444_mt.log`
- `build/n2_ref_probe/cli_after_444_mt.log`
- `build/n2_ref_probe/ctest_release_444_mt.log`
- `build/n2_ref_probe/ctest_asan_444_mt.log`
- `build/n2_ref_probe/fate_444_mt.log`
- `build/n2_ref_probe/red_444p10.log`
- `build/n2_ref_probe/probe_444p10.py`
- `build/n2_ref_probe/probe_444p10.log`
- `build/n2_ref_probe/cli_after_444p10.log`
- `build/n2_ref_probe/ctest_release_444p10.log`
- `build/n2_ref_probe/ctest_asan_444p10.log`
- `build/n2_ref_probe/fate_444p10.log`
- `build/n2_ref_probe/red_444p10_lossy.log`
- `build/n2_ref_probe/probe_444p10_lossy.py`
- `build/n2_ref_probe/probe_444p10_lossy.log`
- `build/n2_ref_probe/cli_after_444p10_lossy.log`
- `build/n2_ref_probe/ctest_release_444p10_lossy.log`
- `build/n2_ref_probe/ctest_asan_444p10_lossy.log`
- `build/n2_ref_probe/fate_444p10_lossy.log`
- `build/n2_ref_probe/red_444p10_mt.log`
- `build/n2_ref_probe/probe_444p10_mt.py`
- `build/n2_ref_probe/probe_444p10_mt.log`
- `build/n2_ref_probe/cli_after_444p10_mt.log`
- `build/n2_ref_probe/ctest_release_444p10_mt.log`
- `build/n2_ref_probe/ctest_asan_444p10_mt.log`
- `build/n2_ref_probe/fate_444p10_mt.log`
- `build/n2_ref_probe/red_444_deblock.log`
- `build/n2_ref_probe/probe_444_deblock.py`
- `build/n2_ref_probe/probe_444_deblock.log`
- `build/n2_ref_probe/cli_after_444_deblock.log`
- `build/n2_ref_probe/ctest_release_444_deblock.log`
- `build/n2_ref_probe/ctest_asan_444_deblock.log`
- `build/n2_ref_probe/fate_444_deblock.log`
- `build/n2_ref_probe/red_444_cdef.log`
- `build/n2_ref_probe/probe_444_cdef.py`
- `build/n2_ref_probe/probe_444_cdef.log`
- `build/n2_ref_probe/cli_after_444_cdef.log`
- `build/n2_ref_probe/ctest_release_444_cdef.log`
- `build/n2_ref_probe/ctest_asan_444_cdef.log`
- `build/n2_ref_probe/fate_444_cdef.log`
- `build/n2_ref_probe/red_444_restoration.log`
- `build/n2_ref_probe/probe_444_restoration.py`
- `build/n2_ref_probe/probe_444_restoration.log`
- `build/n2_ref_probe/cli_after_444_restoration.log`
- `build/n2_ref_probe/ctest_release_444_restoration.log`
- `build/n2_ref_probe/ctest_asan_444_restoration.log`
- `build/n2_ref_probe/fate_444_restoration.log`
- `build/n2_ref_probe/red_444_pe.log`
- `build/n2_ref_probe/probe_444_pe.py`
- `build/n2_ref_probe/probe_444_pe.log`
- `build/n2_ref_probe/cli_after_444_pe.log`
- `build/n2_ref_probe/ctest_release_444_pe.log`
- `build/n2_ref_probe/ctest_asan_444_pe.log`
- `build/n2_ref_probe/fate_444_pe.log`
- `build/n2_ref_probe/red_444p10_pe.log`
- `build/n2_ref_probe/probe_444p10_pe.py`
- `build/n2_ref_probe/probe_444p10_pe.log`
- `build/n2_ref_probe/cli_after_444p10_pe.log`
- `build/n2_ref_probe/ctest_release_444p10_pe.log`
- `build/n2_ref_probe/ctest_asan_444p10_pe.log`
- `build/n2_ref_probe/fate_444p10_pe.log`
- `build/n2_ref_probe/red_444_pe_deblock.log`
- `build/n2_ref_probe/probe_444_pe_deblock.py`
- `build/n2_ref_probe/probe_444_pe_deblock.log`
- `build/n2_ref_probe/cli_after_444_pe_deblock.log`
- `build/n2_ref_probe/ctest_release_444_pe_deblock.log`
- `build/n2_ref_probe/ctest_asan_444_pe_deblock.log`
- `build/n2_ref_probe/fate_444_pe_deblock.log`
- `build/n2_ref_probe/red_422_lossless.log`
- `build/n2_ref_probe/probe_422_lossless.py`
- `build/n2_ref_probe/probe_422_lossless.log`
- `build/n2_ref_probe/cli_after_422_lossless.log`
- `build/n2_ref_probe/ctest_release_422_lossless.log`
- `build/n2_ref_probe/ctest_asan_422_lossless.log`
- `build/n2_ref_probe/fate_422_lossless.log`
- `build/n2_ref_probe/red_422p10_lossless.log`
- `build/n2_ref_probe/probe_422p10_lossless.py`
- `build/n2_ref_probe/probe_422p10_lossless.log`
- `build/n2_ref_probe/cli_after_422p10_lossless.log`
- `build/n2_ref_probe/ctest_release_422p10_lossless.log`
- `build/n2_ref_probe/ctest_asan_422p10_lossless.log`
- `build/n2_ref_probe/fate_422p10_lossless.log`
- `build/n2_ref_probe/red_422_mt.log`
- `build/n2_ref_probe/probe_422_mt.py`
- `build/n2_ref_probe/probe_422_mt.log`
- `build/n2_ref_probe/cli_after_422_mt.log`
- `build/n2_ref_probe/ctest_release_422_mt.log`
- `build/n2_ref_probe/ctest_asan_422_mt.log`
- `build/n2_ref_probe/fate_422_mt.log`

### 8-bit and 10-bit 4:2:2 lossless partial-edge keyframes

- 176x144 1f and 2f, 64x80 1f, 96x64 1f and 40x48 2f for both bit depths;
  single-tile lossless keyframes on the generic keyframe grid at non-64-multiple
  dimensions (single-frame and all-intra multi-frame).
- `encodeKeyframeGridLeaf16` (8-bit) and the HBD `leaf16` lambda generalize the
  lossless chroma walk to 4:2:2: uvX=px/2, uvY=py, 8x16 chroma, BLOCK_8X16,
  full-height chroma tile origin (8-bit). The `chroma422` guards in
  `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeGridHbd10Q` now require
  only non-monochrome lossless frames (no 64-multiple restriction), and create
  drops the 4:2:2 width/height-multiple-of-64 refusal. Multi-tile 4:2:2 stays
  on the 64-multiple tile surface (the existing global multi-tile refusal);
  lossy and low-delay P 4:2:2 remain refused.
- RED evidence:
  - `build/n2_ref_probe/red_422_pe.log`: the extended 8-bit test failed at
    `tools/cli/tests/test_cli.cpp:4932` with REQUIRE_EQ(4, 0) and CLI error
    `4:2:2 keyframes require width/height multiples of 64`.
  - `build/n2_ref_probe/red_422_pe10.log`: the extended 10-bit test failed at
    `tools/cli/tests/test_cli.cpp:5044` with REQUIRE_EQ(4, 0) and CLI error
    `keyframe walk/assembly failed (rc=-4)` (the HBD chroma422 guard rejected
    non-64 dims).
- GREEN measured:
  - Focused 4:2:2 tests: 2 cases / 66 assertions.
  - Full `av1_cli_tests`: 67/67 cases, 950,069 assertions.
  - External probe `build/n2_ref_probe/probe_422_pe.py` over 10 cases (8-bit and
    10-bit for 176x144 1f, 176x144 2f, 64x80 1f, 96x64 1f, 40x48 2f):
    recon_diff=0 and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p /
    yuv422p10le equal to recon/source. FFmpeg acceptance adds
    `y422_pe_lossless_176x144.obu` and `y422p10_pe_lossless_176x144.obu`.
  - Full Release CTest 25/25 in 234.03 s; full Debug ASan CTest 25/25 in
    896.54 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_422_pe.log`
  - `build/n2_ref_probe/red_422_pe10.log`
  - `build/n2_ref_probe/probe_422_pe.py`
  - `build/n2_ref_probe/probe_422_pe_8b.log`
  - `build/n2_ref_probe/probe_422_pe_10b.log`
  - `build/n2_ref_probe/cli_after_422_pe.log`
  - `build/n2_ref_probe/ctest_release_422_pe.log`
  - `build/n2_ref_probe/ctest_asan_422_pe.log`
  - `build/n2_ref_probe/fate_422_pe.log`

### 8-bit 4:2:2 lossy keyframes (64-multiple dimensions)

- 64x64 1f q100, 128x128 1f q100, 128x128 2f q100, 192x128 1f q100,
  256x128 2f q100 2x2 and 128x128 2f q200 2x1; single-tile, multi-tile and
  all-intra multi-frame 8-bit lossy 4:2:2 keyframes at 64-multiple dims.
- AV1's chroma transform for a 64x64 luma block at 4:2:2 is TX_32X32 (the
  adjusted square size, libaom/dav1d table `dav1d_max_txfm_size_for_bs`
  BS_64x64 layout 422), not TX_32X64. The 32x64 chroma block is therefore
  coded as two TX_32X32 DCT_DCT TUs stacked vertically per plane. Each TU
  builds its DC predictor from the current chroma recon (the lower TU sees
  the upper TU's bottom row as its top edge). An initial TX_32X64 experiment
  was rejected by both decoders ("Failed to decode tile data" / corrupt
  frame) and was replaced before this commit.
- `encodeKeyframeGridLeaf64` gained a `chroma422` lossy branch (uvX=px/2,
  uvY=py, uvw<=32, uvh<=64, two 32x32 TUs per plane, prediction at 32x32,
  fwdTxfm2d32x32, quantizeFp32x32, writeBlockCoeffs TX_32X32 with bsize
  BLOCK_32X64, invTxfm2dAdd32x32). The chroma42x guards in
  `encodeFrameKeyframeGridQ`/`encodeKeyframeTilesGrid` allow lossy 4:2:2 at
  64-multiple dims (lossless still covers the partial-edge grid). Both
  coefficient allocations (`encodeKeyframeTileGrid` single-tile and
  `encodeKeyframeTilesGrid` multi-tile) now reserve two 1024-coefficient TUs
  per leaf for 4:2:2; the multi-tile allocation was the cause of an encoder
  crash in the first 2x2/2x1 lossy probe run and was fixed.
- Create accepts 8-bit 4:2:2 lossy single/multi-tile keyframes at 64-multiple
  dims and refuses 10-bit lossy ("10-bit 4:2:2 lossy keyframes are not wired
  yet (8-bit only)"), lossy partial-edge ("8-bit 4:2:2 lossy keyframes
  require width/height multiples of 64 (lossless covers the partial-edge
  grid)"), in-loop filters on lossy frames ("4:2:2 in-loop filters are not
  wired yet (lossy 4:2:2 keyframes only)") and low-delay P.
- RED evidence (`build/n2_ref_probe/red_422_lossy.log`): the extended 8-bit
  4:2:2 test failed at `tools/cli/tests/test_cli.cpp:4933`,
  REQUIRE_EQ(runCli({... "--qp", "100", "--recon" ...}), 0) values 4, 0 with
  CLI error `4:2:2 lossy keyframes are not wired yet (lossless only)`.
- GREEN measured:
  - Focused 8-bit 4:2:2 test: 1 case / 54 assertions.
  - Full `av1_cli_tests`: 67/67 cases, 950,090 assertions.
  - External probe `build/n2_ref_probe/probe_422_lossy.py` over 6 cases:
    enc=0 dec=0 aom=0 on every case, decoded raw yuv422p equals encoder recon
    for both FFmpeg/libdav1d and libaom-av1. FFmpeg acceptance adds
    `y422_lossy_128_2f.obu` and `y422_mt_lossy_128_2f.obu`.
  - Full Release CTest 25/25 in 234.18 s; full Debug ASan CTest 25/25 in
    898.70 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_422_lossy.log`
  - `build/n2_ref_probe/probe_422_lossy.py`
  - `build/n2_ref_probe/probe_422_lossy_8b.log` (initial TX_32X64 rejection)
  - `build/n2_ref_probe/probe_422_lossy_8b_v2.log` (single-tile OK, multi-tile crash)
  - `build/n2_ref_probe/probe_422_lossy_8b_v3.log` (final all cases OK)
  - `build/n2_ref_probe/cli_after_422_lossy.log`
  - `build/n2_ref_probe/ctest_release_422_lossy.log`
  - `build/n2_ref_probe/ctest_asan_422_lossy.log`
  - `build/n2_ref_probe/fate_422_lossy.log`

### 10-bit 4:2:2 lossy keyframes (64-multiple dimensions)

- 64x64 1f q100, 128x128 1f q100, 128x128 2f q100, 192x128 1f q100,
  256x128 2f q100 2x2 and 128x128 2f q200 2x1; single-tile, multi-tile and
  all-intra multi-frame 10-bit lossy 4:2:2 keyframes at 64-multiple dims.
- The HBD `leaf64` lambda in `encodeFrameKeyframeGridHbd10Q` gained a
  `chroma422` lossy branch mirroring the 8-bit slice: uvX=px/2, uvY=py,
  uvw<=32, uvh<=64; two TX_32X32 DCT_DCT TUs stacked vertically per plane,
  each with per-TU DC prediction from the current chroma recon,
  highbdFwdTxfmHb at TX_32X32, quantizeFpHb log_scale 1, writeBlockCoeffs
  TX_32X32 with bsize BLOCK_32X64 and invTxfm2dAddHb32x32. The HBD chroma422
  grid guard now allows lossy 4:2:2 at 64-multiple dims (lossless still
  covers the partial-edge grid). No coefficient-buffer change was needed for
  10-bit because the HBD walk carries recon only.
- Create drops the 10-bit lossy 4:2:2 refusal and keeps the lossy partial-
  edge refusal ("4:2:2 lossy keyframes require width/height multiples of 64
  (lossless covers the partial-edge grid)"), the lossy in-loop filter refusal
  ("4:2:2 in-loop filters are not wired yet (lossy 4:2:2 keyframes only)") and
  the low-delay P refusal.
- Stale test update found by the full CLI run: P4-8's bad10 table still
  expected "10-bit chroma 3 (4:2:2 not wired)" to fail create; it failed at
  `tools/cli/tests/test_cli.cpp:846` and `:847` once 10-bit lossy 4:2:2 was
  admitted. The entry is now "10-bit chroma 4 (invalid)" (enum 4 is not a
  supported chroma format), matching the earlier 4:4:4 stale-entry fix.
- RED evidence (`build/n2_ref_probe/red_422p10_lossy.log`): the extended
  10-bit 4:2:2 test failed at `tools/cli/tests/test_cli.cpp:5120`,
  REQUIRE_EQ(runCli({... "--qp", "100", "--recon" ...}), 0) values 4, 0 with
  CLI error `10-bit 4:2:2 lossy keyframes are not wired yet (8-bit only)`.
- GREEN measured:
  - Focused 10-bit 4:2:2 test: 1 case / 54 assertions.
  - Full `av1_cli_tests`: 67/67 cases, 950,111 assertions.
  - External probe `build/n2_ref_probe/probe_422_lossy.py 10` over 6 cases:
    enc=0 dec=0 aom=0 on every case and FFmpeg/libdav1d and libaom-av1 decode
    raw yuv422p10le equal to encoder recon. FFmpeg acceptance adds
    `y422p10_lossy_128_2f.obu` and `y422p10_mt_lossy_128_2f.obu`.
  - Full Release CTest 25/25 in 234.24 s; full Debug ASan CTest 25/25 in
    898.33 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_422p10_lossy.log`
  - `build/n2_ref_probe/probe_422_lossy.py`
  - `build/n2_ref_probe/probe_422_lossy_10b.log`
  - `build/n2_ref_probe/cli_after_422p10_lossy.log`
  - `build/n2_ref_probe/ctest_release_422p10_lossy.log`
  - `build/n2_ref_probe/ctest_asan_422p10_lossy.log`
  - `build/n2_ref_probe/fate_422p10_lossy.log`

### 8-bit and 10-bit 4:2:2 deblock on lossy keyframes

- 64x64 1f q200, 128x128 2f q100, 128x128 2f q200 2x1, 192x128 1f q100 and
  256x128 2f q200 2x2 for both bit depths; single-tile and multi-tile lossy
  4:2:2 keyframes at 64-multiple dims.
- `applyDeblockToRecon8` / `applyDeblockToRecon10` gained a trailing
  `chroma422` flag and set `ctx.chromaSubsamplingY = (chroma444 ||
  chroma422) ? 0 : 1` (chromaSubsamplingX stays 0 for 4:4:4, 1 otherwise).
  The deblock driver already parameterized chroma planes through
  `pd[1..2].subsamplingX/Y`; no driver change was required.
- `deblockEncRecon` (8-bit) and `keyframeDeblock10` (10-bit) derive full-height
  chroma for 4:2:2 (`ch = (chroma444 || chroma422) ? H : H/2`) and pass the
  flag. Single-tile and multi-tile lossy paths already call these helpers, so
  the generic-grid and multi-tile recon both deblock the chroma planes at
  full height.
- Create now allows `--deblock` for lossy 4:2:2 at 64-multiple dims and
  refuses only CDEF/restoration: "4:2:2 CDEF/restoration are not wired yet
  (lossy 4:2:2 keyframes: deblock only)".
- RED evidence:
  - `build/n2_ref_probe/red_422_deblock.log`: the extended 8-bit 4:2:2 test
    failed at `tools/cli/tests/test_cli.cpp:4962` and the 10-bit test at
    `tools/cli/tests/test_cli.cpp:5175`, REQUIRE_EQ(runCli({... "--qp", "200",
    "--deblock", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2 in-loop
    filters are not wired yet (lossy 4:2:2 keyframes only)`.
- GREEN measured:
  - Focused 4:2:2 tests: 2 cases / 122 assertions (qp 200 deblocked recon
    differs from the unfiltered qp 200 recon and from the source for both bit
    depths; CDEF/restoration remain refused).
  - Full `av1_cli_tests`: 67/67 cases, 950,125 assertions.
  - External probe `build/n2_ref_probe/probe_422_deblock.py` over 10 cases
    (8-bit and 10-bit for 64x64 1f q200, 128x128 2f q100, 128x128 2f q200
    2x1, 192x128 1f q100, 256x128 2f q200 2x2): enc=0 dec=0 aom=0 on every
    case and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p /
    yuv422p10le equal to the deblocked encoder recon. FFmpeg acceptance adds
    `y422_deblock_128_2f.obu` and `y422p10_deblock_128_2f.obu`.
  - Full Release CTest 25/25 in 235.22 s; full Debug ASan CTest 25/25 in
    901.20 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_422_deblock.log`
  - `build/n2_ref_probe/probe_422_deblock.py`
  - `build/n2_ref_probe/probe_422_deblock.log`
  - `build/n2_ref_probe/cli_after_422_deblock.log`
  - `build/n2_ref_probe/ctest_release_422_deblock.log`
  - `build/n2_ref_probe/ctest_asan_422_deblock.log`
  - `build/n2_ref_probe/fate_422_deblock.log`

### 8-bit and 10-bit 4:2:2 CDEF on lossy keyframes

- 64x64 1f q100, 128x128 2f q100, 128x128 2f q200 2x1, 192x128 1f q100 and
  256x128 2f q200 2x2 for both bit depths; single-tile and multi-tile lossy
  4:2:2 keyframes at 64-multiple dims.
- `applyCdefToRecon8` / `applyCdefToRecon10` gained a trailing `chroma422`
  flag: `chh = (chroma444 || chroma422) ? height : height/2` and
  `ctx.chromaSubsamplingX = chroma444 ? 0 : 1`,
  `ctx.chromaSubsamplingY = (chroma444 || chroma422) ? 0 : 1`. The CDEF
  driver already derives chroma filter-block extents from `xdec[pli]` /
  `ydec[pli]` (`miWideL2 = 4 - xdec`, `miHighL2 = 4 - ydec`), so a 32x64
  chroma filter block at 4:2:2 needs no driver change.
- `cdefApplyEnc` (8-bit) and `keyframeCdef10` (10-bit) pass the 4:2:2 flag;
  the recon planes are already full-height half-width at 4:2:2. Single-tile
  and multi-tile lossy paths both call these helpers.
- Create allows `--cdef` for lossy 4:2:2 at 64-multiple dims and refuses only
  restoration: "4:2:2 restoration is not wired yet (lossy 4:2:2 keyframes:
  deblock and CDEF only)".
- RED evidence:
  - `build/n2_ref_probe/red_422_cdef.log`: the extended 8-bit 4:2:2 test
    failed at `tools/cli/tests/test_cli.cpp:5012` and the 10-bit test at
    `tools/cli/tests/test_cli.cpp:5211`, REQUIRE_EQ(runCli({... "--qp", "100",
    "--cdef", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2
    CDEF/restoration are not wired yet (lossy 4:2:2 keyframes: deblock
    only)`.
- GREEN measured:
  - Focused 4:2:2 tests: 2 cases / 136 assertions (qp 100 CDEF recon differs
    from the unfiltered qp 100 recon and from the source for both bit depths;
    restoration remains refused).
  - Full `av1_cli_tests`: 67/67 cases, 950,139 assertions.
  - External probe `build/n2_ref_probe/probe_422_cdef.py` over 10 cases
    (8-bit and 10-bit for 64x64 1f q100, 128x128 2f q100, 128x128 2f q200
    2x1, 192x128 1f q100, 256x128 2f q200 2x2): enc=0 dec=0 aom=0 on every
    case and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p /
    yuv422p10le equal to the CDEF-filtered encoder recon. FFmpeg acceptance
    adds `y422_cdef_128_2f.obu` and `y422p10_cdef_128_2f.obu`.
  - Full Release CTest 25/25 in 235.33 s; full Debug ASan CTest 25/25 in
    901.84 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_422_cdef.log`
  - `build/n2_ref_probe/probe_422_cdef.py`
  - `build/n2_ref_probe/probe_422_cdef.log`
  - `build/n2_ref_probe/cli_after_422_cdef.log`
  - `build/n2_ref_probe/ctest_release_422_cdef.log`
  - `build/n2_ref_probe/ctest_asan_422_cdef.log`
  - `build/n2_ref_probe/fate_422_cdef.log`

### 8-bit and 10-bit 4:2:2 restoration on lossy keyframes

- 64x64 1f q200, 128x128 2f q100, 128x128 2f q200 2x1, 192x128 1f q100 and
  256x128 2f q200 2x2 for both bit depths; single-tile and multi-tile lossy
  4:2:2 keyframes at 64-multiple dims. A second probe runs the combined
  --deblock --cdef --restoration chain on 8 cases.
- `restorationDriveFrame` and `restorationDriveFrameHighbd` gained a trailing
  `chroma422` flag. For 4:2:2, `cw = width/2`, `ch = height`, and the
  restoration driver is configured with `cm.subsamplingX = 1`,
  `cm.subsamplingY = 0` (SaverCm too); the HBD drive forwards the flag to its
  8-bit downshifted search. The restoration core and pick driver already
  parameterize stripe/unit geometry and plane rectangles by independent
  ss_x/ss_y, so no l10 core change was needed.
- Encoder call sites (single-tile 8-bit, single-tile HBD, multi-tile HBD,
  multi-tile 8-bit) pass the 4:2:2 flag and set their emission SaverCm
  subsamplingY to 0. The header chroma unit-size bit remains gated on
  min(subsamplingX, subsamplingY) != 0, which is 0 for 4:2:2 (decoder derives
  chroma unit size from luma, matching the equal 64-unit output).
- Create now accepts all three loop filters for lossy 4:2:2 keyframes at
  64-multiple dims; low-delay P and lossy partial-edge refusals are unchanged.
- RED evidence:
  - `build/n2_ref_probe/red_422_restoration.log`: the extended 8-bit 4:2:2
    test failed at `tools/cli/tests/test_cli.cpp:5030` and the 10-bit test at
    `tools/cli/tests/test_cli.cpp:5244`, REQUIRE_EQ(runCli({... "--qp", "100",
    "--restoration", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2
    restoration is not wired yet (lossy 4:2:2 keyframes: deblock and CDEF
    only)`.
- GREEN measured:
  - Focused 4:2:2 tests: 2 cases / 150 assertions (qp 100 128x128 restored
    recon differs from the unfiltered recon and from the source for both bit
    depths).
  - Full `av1_cli_tests`: 67/67 cases, 950,153 assertions.
  - External probe `build/n2_ref_probe/probe_422_restoration.py` over 10 cases
    (8/10-bit for 64x64 1f q200, 128x128 2f q100, 128x128 2f q200 2x1,
    192x128 1f q100, 256x128 2f q200 2x2): enc=0 dec=0 aom=0 on every case and
    FFmpeg/libdav1d and libaom-av1 decode raw yuv422p/yuv422p10le equal to the
    restored encoder recon.
  - External probe `build/n2_ref_probe/probe_422_filters.py` over 8 combined
    --deblock --cdef --restoration cases (8/10-bit for 64x64 1f q100, 128x128
    2f q100, 128x128 2f q200 2x1, 256x128 2f q200 2x2): all OK with decoded
    raw equal to the fully filtered encoder recon.
  - FFmpeg acceptance adds `y422_restoration_128_2f.obu`,
    `y422_filters_128_2f.obu`, `y422p10_restoration_128_2f.obu` and
    `y422p10_filters_128_2f.obu`.
  - Full Release CTest 25/25 in 235.65 s; full Debug ASan CTest 25/25 in
    905.74 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_422_restoration.log`
  - `build/n2_ref_probe/probe_422_restoration.py`
  - `build/n2_ref_probe/probe_422_restoration.log`
  - `build/n2_ref_probe/probe_422_filters.py`
  - `build/n2_ref_probe/probe_422_filters.log`
  - `build/n2_ref_probe/cli_after_422_restoration.log`
  - `build/n2_ref_probe/ctest_release_422_restoration.log`
  - `build/n2_ref_probe/ctest_asan_422_restoration.log`
  - `build/n2_ref_probe/fate_422_restoration.log`

### CDEF on partial-edge keyframes (8/10-bit 4:2:0 and 4:4:4)

- 176x144 q100, 40x48 q200 and 128x96 q100 for 8-bit and 10-bit 4:4:4 and
  4:2:0; single-tile partial-edge keyframes on the generic keyframe grid
  (64x64 roots plus 16x16 leaves and clipped 64x64 leaves).
- `applyCdefToRecon8` / `applyCdefToRecon10` now accept any positive
  multiple-of-4 geometry: filter-block counts use ceil (`(width + 63) / 64`,
  `(height + 63) / 64`), and the mi-grid bsize per MI comes from
  `keyframeTreeMiBsize(width, height)` instead of a uniform BLOCK_64X64 fill
  (for 64-aligned frames the two are identical). The CDEF driver's
  `computeCdefList` reads the per-MI bsize and its `frameRight` / `frameBottom`
  flags clamp filter blocks at the frame edge, so no CDEF driver change was
  needed.
- Create no longer refuses `--cdef` on non-64-multiple lossy frames (the
  refusal was format-independent). CDEF now works on partial-edge 4:2:0 and
  4:4:4 keyframes; 4:2:2 lossy remains restricted to 64-multiple geometries by
  its own lossy partial-edge refusal.
- RED evidence:
  - `build/n2_ref_probe/red_pe_cdef.log`: l6 unit test
    `P5 CDEF-1: applyCdefToRecon8 accepts partial-edge / 64x64 and refuses
    null` failed at `src/l6_pipeline/tests/test_p5_cdef_apply.cpp:83`
    with CHECK(applyCdefToRecon8(..., 176, 144, ...)) false.
  - `build/n2_ref_probe/red_pe_cdef_cli.log`: CLI tests failed at
    `tools/cli/tests/test_cli.cpp:3699` (4:2:0 176x144 CDEF),
    `tools/cli/tests/test_cli.cpp:4622` (8-bit 4:4:4 176x144 CDEF) and
    `tools/cli/tests/test_cli.cpp:4865` (10-bit 4:4:4 176x144 CDEF), all
    REQUIRE_EQ(runCli({... "--qp", "100", "--cdef", "--recon" ...}), 0)
    values 4, 0 with CLI error `CDEF requires width/height multiples of 64
    (the uniform-dlist apply is exact for full 64x64 filter blocks; partial-
    edge geometries are a named follow-up)`.
- GREEN measured:
  - Focused l6 unit test: 1 case / 4 assertions; focused CLI tests: 3 cases /
    155 assertions.
  - Full `av1_cli_tests`: 67/67 cases, 950,166 assertions.
  - External probe `build/n2_ref_probe/probe_pe_cdef.py` over 12 cases
    (4:4:4 and 4:2:0, 8-bit and 10-bit; 176x144 q100, 40x48 q200, 128x96
    q100): each CDEF recon differs from the unfiltered qp recon, and
    FFmpeg/libdav1d and libaom-av1 decode raw equal to the CDEF-filtered
    encoder recon.
  - External probe `build/n2_ref_probe/probe_pe_df.py` over the same 12
    geometries with --deblock --cdef: all OK with decoded raw equal to the
    deblocked+CDEF encoder recon.
  - FFmpeg acceptance adds `y444_pe_cdef_176x144.obu`,
    `y444p10_pe_cdef_176x144.obu` and `y420_pe_cdef_176x144.obu`.
  - Full Release CTest 25/25 in 235.93 s; full Debug ASan CTest 25/25 in
    910.96 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_pe_cdef.log`
  - `build/n2_ref_probe/red_pe_cdef_cli.log`
  - `build/n2_ref_probe/probe_pe_cdef.py`
  - `build/n2_ref_probe/probe_pe_cdef.log`
  - `build/n2_ref_probe/probe_pe_df.py`
  - `build/n2_ref_probe/probe_pe_df.log`
  - `build/n2_ref_probe/cli_after_pe_cdef.log`
  - `build/n2_ref_probe/ctest_release_pe_cdef.log`
  - `build/n2_ref_probe/ctest_asan_pe_cdef.log`
  - `build/n2_ref_probe/fate_pe_cdef.log`

### 8-bit and 10-bit lossy partial-edge 4:2:2 keyframes

- 176x144 1f and 2f, 64x80 1f, 96x64 1f, 40x48 2f and 128x96 1f for both bit
  depths; single-tile lossy 4:2:2 keyframes on the generic keyframe grid
  (64x64 roots plus 16x16 partial-edge leaves and clipped 64x64 leaves). A
  second probe runs --deblock --cdef on 176x144 2f and 128x96 1f.
- AV1 chroma transform for a 16x16 luma block at 4:2:2 is TX_8X16 (dav1d
  BS_16x16 layout-422 table RTX_8X16): the 8x16 chroma block is one TX_8X16
  DCT_DCT TU per plane. The transforms library gained:
  - `defaultScan8x16`: the SVT av1 init_iscan default scan formula at W=8,
    H=16 (tall block, r-increasing up-right diagonals).
  - `quantizeFp8x16`: quantizeFpN at n_coeffs=128 and log_scale 0
    (av1_get_tx_scale_tab[TX_8X16] = 0), matching quantizeFpHb at the same
    size/scale.
- `encodeKeyframeGridLeaf16` (8-bit) and the HBD `leaf16` lambda gained
  chroma422 lossy branches: uvX=px/2, uvY=py, uvw<=8, uvh<=16, per-plane
  8x16 DC prediction from current recon, fwdTxfm2d8x16 / highbdFwdTxfmHb at
  TX_8X16, quantizeFp8x16 / quantizeFpHb(128,0), writeBlockCoeffs TX_8X16 /
  BLOCK_8X16, invTxfm2dAdd8x16 / invTxfm2dAddHb8x16, writing the visible
  8x16 chroma region. KeyframeGridCtx gained uscan8x16, initialized in both
  encodeFrameKeyframeGridQ and encodeFrameKeyframeTilesQ; the HBD walk
  initializes its local scan8x16. The chroma422 grid guards now reject only
  monochrome; 4:2:2 lossy partial-edge geometry is validated by the existing
  generic grid checks.
- Create drops the 4:2:2 lossy non-64 refusal; partial-edge lossy 4:2:2
  therefore allows deblock and CDEF (both already support partial edges) and
  keeps the restoration 64-multiple refusal. Multi-tile 4:2:2 remains on the
  64-multiple tile surface.
- RED evidence:
  - `build/n2_ref_probe/red_422_lossy_pe_transforms.log`: the new transforms
    tests failed to compile with `defaultScan8x16` / `quantizeFp8x16` not
    members of transforms (test_txshapes.cpp:1637, :1653, :1662).
  - `build/n2_ref_probe/red_422_lossy_pe.log`: the extended 8-bit 4:2:2 test
    failed at `tools/cli/tests/test_cli.cpp:5069` and the 10-bit test at
    `tools/cli/tests/test_cli.cpp:5308`, REQUIRE_EQ(runCli({... "--qp",
    "100", "--recon" ...}), 0) values 4, 0 with CLI error `4:2:2 lossy
    keyframes require width/height multiples of 64 (lossless covers the
    partial-edge grid)`.
- GREEN measured:
  - Focused l3 tests: 2 cases / 133 assertions; focused 4:2:2 CLI tests:
    2 cases / 176 assertions.
  - Full `av1_cli_tests`: 67/67 cases, 950,192 assertions.
  - External probe `build/n2_ref_probe/probe_422_lossy_pe.py` over 16 cases
    (8-bit and 10-bit for 176x144 1f/2f, 64x80 1f, 96x64 1f,
    40x48 2f, 128x96 1f plain lossy, plus --deblock --cdef for 176x144 2f and
    128x96 1f): enc=0 dec=0 aom=0 on every case, recon differs from the
    source, and FFmpeg/libdav1d and libaom-av1 decode raw yuv422p /
    yuv422p10le equal to encoder recon.
  - FFmpeg acceptance adds `y422_pe_lossy_176x144.obu`,
    `y422_pe_filters_176x144.obu`, `y422p10_pe_lossy_176x144.obu` and
    `y422p10_pe_filters_176x144.obu`.
  - Full Release CTest 25/25 in 236.11 s; full Debug ASan CTest 25/25 in
    912.50 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_422_lossy_pe_transforms.log`
  - `build/n2_ref_probe/red_422_lossy_pe.log`
  - `build/n2_ref_probe/l3_8x16.log`
  - `build/n2_ref_probe/probe_422_lossy_pe.py`
  - `build/n2_ref_probe/probe_422_lossy_pe.log`
  - `build/n2_ref_probe/cli_after_422_lossy_pe.log`
  - `build/n2_ref_probe/cli_after_422_lossy_pe_full.log`
  - `build/n2_ref_probe/ctest_release_422_lossy_pe.log`
  - `build/n2_ref_probe/ctest_asan_422_lossy_pe.log`
  - `build/n2_ref_probe/fate_422_lossy_pe.log`

### Restoration on partial-edge keyframes (4:2:0, 4:4:4 and 4:2:2, 8/10-bit)

- 176x144 1f (restoration alone), 176x144 2f (--deblock --cdef --restoration),
  40x48 2f (restoration alone) and 128x96 1f (--deblock --cdef --restoration)
  for 4:2:0, 4:4:4 and 4:2:2 at both bit depths (24 external-probe cases).
- `restorationDriveFrame` and `restorationDriveFrameHighbd` no longer require
  64-multiple dimensions. Unit counts use ceil: `unitsCols = (width + 63) /
  64`, `unitsRows = (height + 63) / 64`; the encoder's four `restUnits`
  calculations use the same ceil product. Create drops the restoration
  non-64 refusal (the restoration mode/unit-size checks stay).
- **Crash found by the probe and fixed:** the first run failed 2 of 24 cases
  with exit 0xC0000005 (4:2:0 8-bit and 10-bit, 128x96, full filter chain).
  ASan pinned a heap-buffer-overflow WRITE in `searchNorestoreSeg`
  (`src/l10_filters/restoration_pick.cpp:2685`) 16 bytes before the
  `RestUnitSearchInfo` array. Cause: the drive set
  `restSegmentsColumnCount = unitsCols`, `restSegmentsRowCount = unitsRows`
  but called `restorationSegSearch(..., segment_index = 0)` once, so only
  segment 0 (the first unit) was searched; for a 4:2:0 128x96 chroma plane
  (64x48, unit size 64) the segment-0 y-loop computed `yend = 64` against
  `tile_h = 48`, iterated past the plane's last unit and indexed out of
  bounds. The drive now runs a single segment (`restSegmentsColumnCount = 1`,
  `restSegmentsRowCount = 1`), matching SVT's PARALLEL_LEVEL_1 configuration,
  so segment 0 covers every unit of each plane and the loop exits on the
  plane's own tile height. The fixed ASan CLI run exits 0.
- Existing 64-multiple restoration probes were re-run after the single-segment
  change: `probe_422_restoration.py` (10 cases), `probe_422_filters.py` (8
  cases) and `probe_444_restoration.py` all still pass with decoded raw equal
  to encoder recon.
- RED evidence (`build/n2_ref_probe/red_pe_restoration.log`):
  - 4:2:0 test failed at `tools/cli/tests/test_cli.cpp:3987`;
  - 8-bit 4:4:4 partial-edge test at `tools/cli/tests/test_cli.cpp:4665`;
  - 10-bit 4:4:4 partial-edge test at `tools/cli/tests/test_cli.cpp:4911`;
  - 8-bit 4:2:2 test at `tools/cli/tests/test_cli.cpp:5145`;
  - 10-bit 4:2:2 test at `tools/cli/tests/test_cli.cpp:5394`;
  all REQUIRE_EQ(runCli({... "--qp", "100", "--restoration", "--recon" ...}),
  0) values 4, 0 with CLI error `restoration requires width/height multiples
  of 64 (the 64x64 restoration unit grid is exact for the uniform NONE-leaf
  grid; partial-edge geometries are a named follow-up)`. A 4:2:0 176x144
  noisy plain-vs-restored check asserts the restored recon differs from the
  unfiltered qp 100 recon.
- GREEN measured:
  - Focused CLI tests: 5 cases / 386 assertions.
  - Full `av1_cli_tests`: 67/67 cases, 950,211 assertions.
  - External probe `build/n2_ref_probe/probe_pe_restoration.py` over 24 cases
    (4:2:0, 4:4:4, 4:2:2; 8-bit and 10-bit; 176x144 1f restoration, 176x144 2f
    full chain, 40x48 2f restoration, 128x96 1f full chain): enc=0 dec=0 aom=0
    on every case and FFmpeg/libdav1d and libaom-av1 decode raw equal to the
    filtered encoder recon.
  - FFmpeg acceptance adds `y420_pe_restoration_176x144.obu`,
    `y444_pe_restoration_176x144.obu`, `y444p10_pe_restoration_176x144.obu`,
    `y422_pe_restoration_176x144.obu` and `y422p10_pe_restoration_176x144.obu`.
  - Full Release CTest 25/25 in 239.74 s; full Debug ASan CTest 25/25 in
    942.32 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_pe_restoration.log`
  - `build/n2_ref_probe/asan_pe_rest_crash.log`
  - `build/n2_ref_probe/asan_pe_rest_retest.log`
  - `build/n2_ref_probe/probe_pe_restoration.py`
  - `build/n2_ref_probe/probe_pe_restoration.log`
  - `build/n2_ref_probe/probe_422_restoration_after_pe.log`
  - `build/n2_ref_probe/probe_422_filters_after_pe.log`
  - `build/n2_ref_probe/probe_444_restoration_after_pe.log`
  - `build/n2_ref_probe/cli_after_pe_restoration.log`
  - `build/n2_ref_probe/cli_after_pe_restoration_full.log`
  - `build/n2_ref_probe/ctest_release_pe_restoration.log`
  - `build/n2_ref_probe/ctest_asan_pe_restoration.log`
  - `build/n2_ref_probe/fate_pe_restoration.log`

### Multi-tile keyframes on the partial-edge grid (4:2:0, 4:4:4 and 4:2:2)

- 176x144 1f lossless --tiles 2x2, 176x144 1f --qp 100 --deblock --cdef
  --restoration --tiles 2x2 and --tiles 2x1, 128x96 2f --qp 100 --deblock
  --cdef --restoration --tiles 2x1, for 4:2:0, 4:4:4 and 4:2:2 at both bit
  depths (24 external-probe cases).
- `keyframeUniformTiles` no longer requires 64-multiple frame dimensions: it
  accepts multiples of 8, uses ceil SB counts (`(W+63)/64`, `(H+63)/64`), and
  the existing colEndPx/rowEndPx clamp already limits the last tile to W/H
  (e.g. 176x144 with 2x2 tiles: 128 + 48 wide and 128 + 16 high).
- 8-bit `encodeFrameKeyframeTilesQ` fixes its per-tile SB loop bounds to ceil
  (`r1 = (re+63)/64`, `c1 = (ce+63)/64`); the global-coordinate walk then
  handles partial last tiles and their 16x16 leaves. Its 4:4:4 guard now
  rejects only monochrome (partial-edge 4:4:4 was gated on 64-multiple).
- 10-bit `encodeKeyframeTilesGrid10` drops its top-level 64-multiple guard and
  its per-tile `(tw % 64) != 0 || (th % 64) != 0` refusal; the tile-local HBD
  walk accepts partial tile dimensions and slices/copies the matching
  full-height chroma (4:2:2) or half-height chroma (4:2:0) tiles. Create also
  drops the 10-bit multi-tile and generic multi-tile 64-multiple refusals.
- RED evidence (`build/n2_ref_probe/red_mt_pe.log`), captured against the
  pre-implementation tree with the new tests in place:
  - P4-4 176x144 --tiles 2x1 failed at `tools/cli/tests/test_cli.cpp:3041`
    (`CHECK_EQ(4, 0)`) and `:3042` (`exists(out)` false);
  - 8-bit 4:4:4 partial-edge full-chain 2x1 at `tools/cli/tests/test_cli.cpp:4674`;
  - 10-bit 4:4:4 partial-edge 2x1 at `:4928`;
  - 8-bit 4:2:2 176x144 2x2 lossless at `:5084`;
  - 10-bit 4:2:2 176x144 2x2 lossless at `:5303`;
  all REQUIRE_EQ(4, 0), with CLI errors `multi-tile keyframe walk requires
  width/height multiples of 64` (8-bit) and `10-bit multi-tile keyframes
  require width/height multiples of 64` (10-bit). P4-4's stale BadCfg entries
  `176x144 tiles` and `1280x720 tiles` were replaced by `72x64 tiles` (an
  invalid grid geometry) now that partial-edge multi-tile is admitted.
- Stale l6 unit test found by the first full CTest run: `test_p4_4_tiles.cpp`
  still expected `keyframeUniformTiles(1280, 720, 1, 0, ...)` and
  `(256, 176, 1, 0, ...)` to return 0 (non-64-multiple refusal); the pipeline
  target failed at `src/l6_pipeline/tests/test_p4_4_tiles.cpp:174` and `:175`
  (`2 == 0`). The test now asserts the partial tile geometry (176x144 2x2 =>
  128+48 / 128+16, 1280x720 2x1 => 640+640 / 720, 256x176 => one tile) and
  keeps the log2/grid refusals.
- GREEN measured:
  - Focused l6 unit test: 1 case / 79 assertions; focused CLI tests: 5 cases /
    351 assertions.
  - Full `av1_cli_tests`: 67/67 cases, 950,238 assertions.
  - External probe `build/n2_ref_probe/probe_pe_mt.py` over 24 cases (4:2:0,
    4:4:4, 4:2:2; 8-bit and 10-bit; 176x144 lossless 2x2; 176x144 qp 100
    full-chain 2x2 and 2x1; 128x96 2f qp 100 full-chain 2x1): enc=0 dec=0
    aom=0 on every case and FFmpeg/libdav1d and libaom-av1 decode raw equal to
    encoder recon.
  - FFmpeg acceptance adds `y420_pe_tiles_176x144.obu`,
    `y444_pe_tiles_176x144.obu`, `y444p10_pe_tiles_176x144.obu`,
    `y422_pe_tiles_176x144.obu` and `y422p10_pe_tiles_176x144.obu`.
  - Full Release CTest 25/25 in 239.97 s; full Debug ASan CTest 25/25 in
    954.06 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_mt_pe.log`
  - `build/n2_ref_probe/probe_pe_mt.py`
  - `build/n2_ref_probe/probe_pe_mt.log`
  - `build/n2_ref_probe/cli_after_pe_mt.log`
  - `build/n2_ref_probe/ctest_release_pe_mt.log`
  - `build/n2_ref_probe/ctest_asan_pe_mt.log`
  - `build/n2_ref_probe/fate_pe_mt.log`

### Lossless 8x8 partial-edge keyframe leaves (4:2:0, 4:4:4 and 4:2:2)

- Geometry: `keyframeGridValidNode` gains an `allow8x8` mode. With it, an
  incomplete 16x16 node splits into 8x8 children instead of being refused, and
  an 8x8 node is a leaf when both halves lie inside the frame. `keyframeGridCountNode`
  and `keyframeGridLeafCount` count the same tree. `keyframeLosslessGeometryValid`
  enables the mode; `keyframeGridGeometryValid` (lossy) and
  `keyframeHbdGeometryValid` (lossy 10-bit) keep the complete-16x16 rule. (Superseded by
  the 8x8 lossy-leaf slice below: the allow8x8 distinction was removed and all three
  validators accept the same tree.)
- Tree walks: 8-bit `encodeKeyframeGridNode` (shared by single-tile and
  multi-tile) and the HBD `node` lambda split incomplete 16x16 nodes, emit the
  8x8 partition symbol and dispatch to `encodeKeyframeGridLeaf8` / `leaf8`.
- Emission: 8x8 lossless leaves code luma as four 4x4 WHT TUs with
  `BLOCK_8X8`; chroma blocks are 4x4 (4:2:0, `BLOCK_4X4`), 8x8 (4:4:4,
  `BLOCK_8X8`) and 4x8 (4:2:2, `BLOCK_4X8`), each covered by 4x4 WHT TUs.
  Lossless CFL is gated on `cbw4 == 1 && cbh4 == 1` (dav1d's lossless CFL rule),
  so only the 4:2:0 8x8 luma leaf writes `cfl_allowed = 1`.
- Create: 8-bit and 10-bit lossless path use `keyframeLosslessGeometryValid`;
  the lossless deblock flag check uses the lossless validator (lossless frames
  bypass the filter). Lossy creates still refuse 72x64 / 24x24 with the
  complete-16x16 requirement.
- RED evidence (`build/n2_ref_probe/red_8x8_lossless.log` and
  `red_8x8_lossless_l6.log`):
  - P4-9 lossless create test failed at `tools/cli/tests/test_cli.cpp:3293`
    with `REQUIRE_EQ(4, 0)` on 72x64 `--lossless`;
  - the new `Checkpoint 1: lossless 8x8 partial-edge keyframe leaves` test
    failed at `tools/cli/tests/test_cli.cpp:3464` with `REQUIRE_EQ(4, 0)` on the
    first 72x64 case;
  - l6 `P4-9: lossless geometry gate` failed at
    `src/l6_pipeline/tests/test_p4_9_lossless.cpp:191`..`:195` (72x64, 88x64,
    64x72, 24x24, 152x88 all `CHECK(false)`).
- GREEN measured:
  - Focused l6 geometry test: 1 case / 18 assertions; focused CLI tests:
    2 cases / 158 assertions.
  - Full `av1_cli_tests`: 68/68 cases, 950,386 assertions.
  - External probe `build/n2_ref_probe/probe_ll_8x8.py` over 36 cases
    (4:2:0/4:4:4/4:2:2, 8/10-bit; 72x64, 88x64, 24x24, 72x72 2f, 72x72 2x2
    tiles, 72x64 2x1 tiles): enc=0 dec=0 aom=0 on every case and
    FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon/source.
  - FFmpeg acceptance adds `ll_8x8_72x64.obu`, `y444_ll_8x8_72x64.obu` and
    `y422_ll_8x8_72x64.obu`.
  - Full Release CTest 25/25 in 242.11 s; full Debug ASan CTest 25/25 in
    965.21 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_8x8_lossless.log`
  - `build/n2_ref_probe/red_8x8_lossless_l6.log`
  - `build/n2_ref_probe/probe_ll_8x8.py`
  - `build/n2_ref_probe/probe_ll_8x8.log`
  - `build/n2_ref_probe/cli_after_ll8.log`
  - `build/n2_ref_probe/ctest_release_ll8.log`
  - `build/n2_ref_probe/ctest_asan_ll8.log`
  - `build/n2_ref_probe/fate_ll8.log`

### 8x8 partial-edge keyframe leaves for lossy frames (4:2:0, 4:4:4 and 4:2:2)

- Geometry: `keyframeGridValidNode` and `keyframeGridGeometryValidInner` drop the
  temporary allow8x8 distinction; every W/H multiple of 8 up to 4096 passes the
  same recursive 16x16/8x8 tree (lossless and lossy, 8-bit and 10-bit).
- 8-bit lossy 8x8 leaf (`encodeKeyframeGridLeaf8`): luma is DC_PRED + TX_8X8
  DCT_DCT; chroma is a 4x4 block with TX_4X4 DCT_DCT (4:2:0), an 8x8 block with
  TX_8X8 (4:4:4), or a 4x8 block with TX_4X8 (4:2:2). CFL is allowed for every
  non-lossless 8x8-leaf chroma block; lossless keeps the 4x4-chroma rule.
- Transforms: `defaultScan4x8` (tall-block up-right diagonal scan at W=4, H=8)
  and `quantizeFp4x8` (32 coefficients, log_scale 0) are wired for 8-bit 4:2:2;
  HBD uses `quantizeFpHb` with the same scan. HBD 4:2:0 4x4 chroma uses
  `fwdTxfm2d4x4N2` with the live bit depth because the pinned highbd forward
  dispatcher no-ops TX_4X4; the reference default estimate path routes 4x4
  through `svt_av1_fwd_txfm2d_4x4`.
- HBD lossy 8x8 leaf (`leaf8` lambda): luma TX_8X8 DCT_DCT; chroma TX_4X4,
  TX_8X8 or TX_4X8 DCT_DCT, with HBD intra prediction and inverse transform.
- Loop filters: `keyframeTreeWalk`/`keyframeTreeMiBsize` split incomplete 16x16
  nodes into 8x8 leaves and write BLOCK_8X8 (bsize 3), so deblock, CDEF and
  restoration build the correct mi-grid and the full chain works on 8x8 leaves.
- Create: 8-bit and 10-bit geometry checks use the unified validators; the
  lossless-specific geometry branches in create are removed.
- RED evidence (`build/n2_ref_probe/red_8x8_lossy.log`,
  `red_8x8_lossy_l6.log`):
  - l3 tests failed to compile: `test_txshapes.cpp:1672`/`:1688`
    (`defaultScan4x8` missing) and `:1697` (`quantizeFp4x8` missing);
  - the extended CLI 8x8 test failed at `tools/cli/tests/test_cli.cpp:3483`
    with `REQUIRE_EQ(4, 0)` on the first lossy 72x64 case;
  - l6 P4-10 HBD geometry failed at `test_p4_10_hbd.cpp:104`/`:105` and l6
    P4-9 lossy geometry at `test_p4_9_lossless.cpp:197`/`:198` (CHECK(false)).
- Stale tests found by the full runs:
  - CLI P4-10 Bad10 entries 72x128, 128x24, 24x128 and 8x8 were expected to be
    refused; they now pass, so the entries became non-multiple-of-8 / zero-dim
    cases (70x128, 128x20, 22x128, 8x0); the full CLI first failed at
    `tools/cli/tests/test_cli.cpp:842`/`:843` for 4 entries (8 assertions).
  - l6 P4-3 geometry predicate expected the old 114,688-cell lattice and
    failed at `test_p4_3_keyframe_grid.cpp:410` with 147,457 failed assertions;
    it now expects all 262,144 multiple-of-8 pairs.
  - P4-4 BadCfg "72x64 tiles" became "40x64 tiles" (one SB column cannot split
    into 2x1 tiles).
- GREEN measured:
  - Focused l3 transforms: 2 cases / 37 assertions; focused l6 geometry:
    2 cases / 29 assertions; focused CLI 8x8 test: 1 case / 278 assertions.
  - Full `av1_l3_transforms_tests`: 256/256 cases, 581,896 assertions; full
    `av1_l6_pipeline_tests`: 573/573 cases, 1,499,054 assertions; full
    `av1_cli_tests`: 68/68 cases, 950,533 assertions.
  - External probe `build/n2_ref_probe/probe_8x8_lossy.py` over 42 cases
    (4:2:0/4:4:4/4:2:2, 8/10-bit; 72x64/88x64/24x24/72x72/72x72 2f with
    --deblock --cdef --restoration, 72x72 2x2 tiles and 72x64 2x1 tiles,
    plus plain qp100 72x64): enc=0 dec=0 aom=0 on every case and
    FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon.
  - FFmpeg acceptance adds `l8_8x8_72x64_full.obu`,
    `y444_l8_8x8_72x64_full.obu` and `y422_l8_8x8_72x64_full.obu`.
  - Full Release CTest 25/25 in 243.23 s; full Debug ASan CTest 25/25 in
    967.49 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_8x8_lossy.log`
  - `build/n2_ref_probe/red_8x8_lossy_l6.log`
  - `build/n2_ref_probe/probe_8x8_lossy.py`
  - `build/n2_ref_probe/probe_8x8_lossy.log`
  - `build/n2_ref_probe/cli_after_ll8_lossy.log`
  - `build/n2_ref_probe/ctest_release_ll8_lossy.log`
  - `build/n2_ref_probe/ctest_asan_ll8_lossy.log`
  - `build/n2_ref_probe/fate_ll8_lossy.log`

### 8-bit lossless low-delay P for 4:4:4 and 4:2:2

- Create: 4:4:4 and 4:2:2 low-delay P (gop_size > 1) is admitted for 8-bit
  lossless (qp 0) only. Lossy 4:4:4/4:2:2 and 10-bit 4:4:4/4:2:2 low-delay P
  are still refused with explicit messages.
- API glue (`emitLowDelayFrame`): 4:4:4 sessions use full-size chroma planes
  and recon vectors; 4:2:2 uses half-width/full-height chroma. `lowDelayPCreate`
  threads chroma444/chroma422 into the encoder state, whose padded prev planes
  and 10-bit buffers follow the same chroma geometry.
- P frames: new `pipeline::encodeFrameInterLosslessChromaQ` codes one 64x64
  tile with zero-MV single-reference LAST prediction (copy the padded
  reference tile into recon), forced inter leaf symbols
  (`writeForcedInterLeafSymbols`) and ONLY_4X4 4x4 WHT residual TUs:
  luma BLOCK_64X64; chroma BLOCK_64X64 (4:4:4, 64x64) or BLOCK_32X64 (4:2:2,
  32x64). It spans the inter CDF frame so carried CDFs advance per tile.
- Keyframes at GOP boundaries: the per-tile keyframe branch calls
  `encodeFrameKeyframeGridQ` with the lossless flag and chroma444/chroma422 on
  the tile-local full-size chroma planes.
- Low-delay helper: `cw/ch`, tile chroma planes/copies/writeback and the
  reference-plane border fill use the chroma format; StreamConfig carries
  chroma444/chroma422/profile (HIGH/PROFESSIONAL); 4:4:4/4:2:2 sessions route
  through the generalized multi-tile helper. Lossless frames bypass deblock,
  CDEF and restoration (baseQIdx == 0).
- RED evidence (`build/n2_ref_probe/red_ldp_ll_chroma.log`):
  - the new `Checkpoint 1: 8-bit lossless low-delay P 4:4:4 and 4:2:2` test
    failed at `tools/cli/tests/test_cli.cpp:3714` with `REQUIRE_EQ(4, 0)` and
    CLI error `4:4:4 low-delay P is not wired (keyframes only)`.
  - First probe-argument fix: `--tiles 2x2`/`4x2` on 192x128 do not match the
    uniform 3x2 low-delay grid; the test uses `--tiles 3x2`.
- Stale tests found by the full CLI run: the 8-bit 4:4:4 refusal check for
  `--lossless --gop 4` at `tools/cli/tests/test_cli.cpp:4930` now expects
  success with 2-frame lossless recon equal to source; lossy 4:4:4 and 4:2:2
  low-delay P checks still expect exit 4.
- GREEN measured:
  - Focused CLI test: 1 case / 68 assertions.
  - Full `av1_cli_tests`: 69/69 cases, 950,604 assertions.
  - External probe `build/n2_ref_probe/probe_ldp_ll_chroma.py` over 10 cases
    (4:4:4 and 4:2:2, 8-bit; 64x64 4f gop4, 128x128 4f gop4, 192x128 4f gop4
    3x2 tiles, 64x64 6f gop3, 128x128 8f gop4): enc=0 dec=0 aom=0 on every case
    and FFmpeg/libdav1d and libaom-av1 decode raw equal to encoder recon
    (lossless recon equals source).
  - FFmpeg acceptance adds `ldp444_lossless_4f.obu` and
    `ldp422_lossless_4f.obu`.
  - Full Release CTest 25/25 in 250.75 s; full Debug ASan CTest 25/25 in
    971.82 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_ldp_ll_chroma.log`
  - `build/n2_ref_probe/probe_ldp_ll_chroma.py`
  - `build/n2_ref_probe/probe_ldp_ll_chroma.log`
  - `build/n2_ref_probe/cli_after_ldp_ll_chroma.log`
  - `build/n2_ref_probe/ctest_release_ldp_ll_chroma.log`
  - `build/n2_ref_probe/ctest_asan_ldp_ll_chroma.log`
  - `build/n2_ref_probe/fate_ldp_ll_chroma.log`

### 8-bit lossy low-delay P for 4:4:4 and 4:2:2

- Create: 8-bit 4:4:4 and 4:2:2 low-delay P (gop_size > 1) is admitted for
  both lossless and lossy; 10-bit 4:4:4/4:2:2 low-delay P remains refused.
- `encodeFrameInterZeroMvChromaQ` (renamed/extended from the lossless-only
  helper): zero-MV single-reference LAST prediction, searched/forced leaf
  plan, and for qindex != 0 a TX_MODE_SELECT tx-size symbol followed by:
  - luma TX_64X64 DCT_DCT on the compacted 32x32 token domain (fwd64, top-left
    compaction, quantizeFp64x64Token, invTxfm2dAdd64x64);
  - chroma TX_32X32 DCT_DCT TUs (four per 64x64 4:4:4 plane, two per 32x64
    4:2:2 plane) coded with BLOCK_64X64 / BLOCK_32X64 and the matching plane
    mi dimensions; the zero-MV prediction is already in recon so no intra DC
    prediction is applied.
- Low-delay helper: keyframes at GOP boundaries for 4:4:4/4:2:2 (including
  the restoration pass-2 re-encode) call encodeFrameKeyframeGridQ with the
  chroma flags and rstTile; P frames call the zero-MV encoder with rstTile on
  the restoration pass. Deblock/CDEF calls pass chroma444/chroma422, the
  restoration drive and frameCm subsampling follow the chroma format, and
  P-frame deblock block decisions are filled with LAST/NEARESTMV/skip=0/
  tx_depth=0. Chroma coefficient buffers are 4096 entries per plane so a
  4:4:4 leaf's four 1024-entry TU slots fit.
- Bug found and fixed during the first external probe (all lossy cases
  decoded as prediction-only): the P-frame leaf needs the TX_MODE_SELECT
  tx-size symbol (`writeSearchedInterLeafTxSize(w, BLOCK_64X64, 0, 0, 16,
  16)`) before the coefficient chains. Without it the decoder consumed the
  first coefficient bits as the tx-size symbol and read eob=0; adding it makes
  FFmpeg/libdav1d and libaom-av1 decode exact recon. The leaf symbol writer is
  `writeSearchedInterLeafSymbols(w, fc, 13, 0,0,0,0,0,1,0)` (NEARESTMV,
  zero MV, predmv 0, drl 0, allow_high_precision_mv 1, skip 0).
- A first crash (0xC0000409 heap corruption) was the 1024-entry chroma
  coefficient vector in lowDelayPEncodeMultiTile being too small for a 4:4:4
  keyframe leaf (four 1024-entry TUs per plane); the buffers are now 4096.
- RED evidence (`build/n2_ref_probe/red_ldp_lossy_chroma.log`, captured against
  the pre-implementation tree by saving/reverting/reapplying
  `impl_ldp_lossy_chroma.patch`):
  - the extended test failed at `tools/cli/tests/test_cli.cpp:3742` with
    `REQUIRE_EQ(4, 0)` and CLI error `4:4:4 low-delay P is wired only for
    8-bit lossless (zero-MV); lossy 4:4:4 and 10-bit 4:4:4 low-delay P are
    later slices`.
- Stale tests updated: 8-bit 4:4:4 and 4:2:2 lossy `--gop 4` refusal checks
  became positive 2-frame recon checks (`recon != source`).
- GREEN measured:
  - Focused CLI test: 1 case / 126 assertions.
  - Full `av1_cli_tests`: 69/69 cases, 950,670 assertions.
  - External probe `build/n2_ref_probe/probe_ldp_lossy_chroma.py` over 12 cases
    (4:4:4 and 4:2:2, 8-bit; 64x64 4f gop4 plain and full-chain, 128x128 4f
    gop4 full, 192x128 4f gop4 3x2 full, 64x64 6f gop3 full, 128x128 8f gop4
    full): enc=0 dec=0 aom=0 on every case and FFmpeg/libdav1d and libaom-av1
    decode raw equal to encoder recon. The lossless chroma probe (10 cases) was
    re-run and stays ALL_OK with the updated symbol writer.
  - FFmpeg acceptance adds `ldp444_lossy_full_4f.obu` and
    `ldp422_lossy_full_4f.obu`.
  - Full Release CTest 25/25 in 244.35 s; full Debug ASan CTest 25/25 in
    980.40 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_ldp_lossy_chroma.log`
  - `build/n2_ref_probe/impl_ldp_lossy_chroma.patch`
  - `build/n2_ref_probe/probe_ldp_lossy_chroma.py`
  - `build/n2_ref_probe/probe_ldp_lossy_chroma.log`
  - `build/n2_ref_probe/probe_ldp_ll_chroma_recheck.log`
  - `build/n2_ref_probe/cli_after_ldp_lossy_chroma.log`
  - `build/n2_ref_probe/ctest_release_ldp_lossy_chroma.log`
  - `build/n2_ref_probe/ctest_asan_ldp_lossy_chroma.log`
  - `build/n2_ref_probe/fate_ldp_lossy_chroma.log`

### 10-bit low-delay P for 4:4:4 and 4:2:2

- New pipeline API `encodeFrameInterZeroMvChromaHbd10Q`: one 64x64 tile with
  zero-MV single-reference LAST prediction, searched leaf plan, TX_MODE_SELECT
  tx-size symbol for qindex != 0, optional restoration block, and:
  - qindex 0: HBD 4x4 WHT residual TUs (luma BLOCK_64X64; chroma BLOCK_64X64
    for 4:4:4 or BLOCK_32X64 for 4:2:2);
  - qindex != 0: HBD TX_64X64 luma DCT_DCT (highbdFwdTxfmHb TX_64X64, top-left
    32x32 compaction, quantizeFpHb log_scale 2, invTxfm2dAddHb64x64) and
    TX_32X32 chroma TUs (four per 64x64 4:4:4 plane, two per 32x64 4:2:2
    plane; quantizeFpHb log_scale 1, invTxfm2dAddHb32x32).
- `lowDelayPEncodeFrame10`: cw/ch and tile chroma planes/copies/writeback follow
  the chroma format; keyframes and restoration pass-2 keyframes call
  encodeFrameKeyframeGridHbd10Q with chroma444/chroma422 and rstTile; P frames
  and pass-2 P frames call the zero-MV HBD encoder (rstTile on pass 2) and fill
  the P deblock block decisions (LAST/NEARESTMV/skip=0/tx_depth=0).
- HBD filter/restoration wiring: applyDeblockToRecon10 and applyCdefToRecon10
  receive chroma444/chroma422; restorationDriveFrameHighbd receives the same
  flags and frameCm uses 0/0 (4:4:4) or 1/0 (4:2:2) subsampling.
- API glue: the 10-bit branch of emitLowDelayFrame builds cw/ch 16-bit source
  and recon vectors; create admits 10-bit 4:4:4/4:2:2 low-delay P (the 8-bit
  only refusal is removed). StreamConfig carries chroma444/chroma422/profile.
- Bug found and fixed by the first probe (frame 0 matched, P frames did not):
  `copyReconToPrev16` still copied chroma with `width/2`, `height/2` and
  stride `width/2 + 2*kF1Border`. For 4:4:4/4:2:2 the 10-bit prevU16/prevV16
  buffers use cw/ch and stride cw + 2*kF1Border, so the reference chroma was
  misplaced. Generalizing the copy and border extension made all 14 probe cases
  decode equal to encoder recon.
- RED evidence (`build/n2_ref_probe/red_ldp_hbd_chroma.log`, captured against
  the pre-implementation tree by saving/reverting/reapplying
  `impl_ldp_hbd_chroma.patch`):
  - the extended CLI test failed at `tools/cli/tests/test_cli.cpp:3719` with
    `REQUIRE_EQ(4, 0)` and CLI error `4:4:4 low-delay P is wired only for
    8-bit (zero-MV); 10-bit 4:4:4 low-delay P is a later slice`.
- Stale tests updated: the 10-bit 4:2:2 lossy `--gop 4` refusal check became a
  positive 2-frame recon check; test 72x64 10-bit 4:4:4/4:2:2 low-delay P
  refusals (64-multiple requirement) remain.
- GREEN measured:
  - Focused CLI test: 1 case / 188 assertions.
  - Full `av1_cli_tests`: 69/69 cases, 950,736 assertions.
  - External probe `build/n2_ref_probe/probe_ldp_hbd_chroma.py` over 14 cases
    (4:4:4 and 4:2:2, 10-bit; 64x64 4f gop4 lossless, plain and full-chain,
    128x128 4f full, 192x128 4f 3x2 full, 64x64 6f gop3 full, 128x128 8f gop4
    full): enc=0 dec=0 aom=0 on every case and FFmpeg/libdav1d and libaom-av1
    decode raw equal to encoder recon.
  - FFmpeg acceptance adds `ldp444p10_lossless_4f.obu`,
    `ldp444p10_lossy_full_4f.obu`, `ldp422p10_lossless_4f.obu` and
    `ldp422p10_lossy_full_4f.obu`.
  - Full Release CTest 25/25 in 247.97 s; full Debug ASan CTest 25/25 in
    996.20 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_ldp_hbd_chroma.log`
  - `build/n2_ref_probe/impl_ldp_hbd_chroma.patch`
  - `build/n2_ref_probe/probe_ldp_hbd_chroma.py`
  - `build/n2_ref_probe/probe_ldp_hbd_chroma.log`
  - `build/n2_ref_probe/cli_after_ldp_hbd_chroma.log`
  - `build/n2_ref_probe/ctest_release_ldp_hbd_chroma.log`
  - `build/n2_ref_probe/ctest_asan_ldp_hbd_chroma.log`
  - `build/n2_ref_probe/fate_ldp_hbd_chroma.log`

### 12-bit 4:4:4 and 4:2:2 keyframes

- y4m reader: accepts `444p12` and `422p12` (2-byte little-endian samples,
  bitDepth 12, chroma 4:4:4/4:2:2); 420p12/mono12 remain unsupported input.
- Stream writer: validateStream admits PROFESSIONAL profile (2) for 12-bit
  4:4:4 (subsampling 0/0) and 4:2:2 (1/0); 8/10-bit 4:4:4 still uses HIGH
  profile (1). makeStreamConfig picks profile 2 for 12-bit 4:4:4. The existing
  sequence-header bit-depth writer emits high_bitdepth=1, twelve_bit=1 and the
  PROFESSIONAL subsampling bits.
- HBD keyframe walk: encodeFrameKeyframeGridHbd10Q takes a trailing bitDepth
  (default 10); `bd` is no longer constexpr 10. emitHbdLossless4x4TU takes a
  bd argument used by the highbd intra predictor and iwht4x4_16Add/1Add.
  Lossy 12-bit uses the same HBD transforms/prediction and quant tables with
  bd=12 (buildQuantTablesBd(qindex, 12, qt)); 12-bit values fit uint16.
- API/CLI: bit_depth 12 is admitted for 4:4:4/4:2:2 keyframes only; 12-bit
  low-delay P, 12-bit in-loop filters and 12-bit 4:2:0/mono are refused with
  explicit messages. The 10-bit send_frame/recon checks are now >=10 so 12-bit
  uses 2-byte LE strides and 16-bit recon output.
- Refusals kept at this slice: 12-bit low-delay P (`--gop 4`), 12-bit `--deblock`/`--cdef`/
  `--restoration` (the 12-bit `--deblock` refusal is removed by the 12-bit deblock slice
  below).
- RED evidence (`build/n2_ref_probe/red_key12.log`, captured against the
  pre-implementation tree by saving/reverting/reapplying `impl_key12.patch`):
  the new CLI test failed at `tools/cli/tests/test_cli.cpp:3939` with
  `REQUIRE_EQ(3, 0)` and input error `y4m chroma 444p12 is not supported`.
- GREEN measured:
  - Focused CLI test: 1 case / 136 assertions.
  - Full `av1_cli_tests`: 70/70 cases, 950,872 assertions.
  - External probe `build/n2_ref_probe/probe_12bit_keyframes.py` over 20 cases
    (4:4:4 and 4:2:2, 12-bit; 64x64 1f lossless/q100, 128x128 2f q100,
    192x128 2x2 q100, 176x144 lossless/q100, 40x48 lossless/q100, 72x64
    lossless/q100, covering 16x16 and 8x8 partial-edge leaves): enc=0 dec=0
    aom=0 on every case and FFmpeg/libdav1d and libaom-av1 decode raw equal to
    encoder recon.
  - FFmpeg acceptance adds `y444p12_64x64_lossless.obu`,
    `y444p12_64x64_q100.obu`, `y422p12_64x64_lossless.obu` and
    `y422p12_64x64_q100.obu`.
  - Full Release CTest 25/25 in 246.38 s; full Debug ASan CTest 25/25 in
    997.66 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_key12.log`
  - `build/n2_ref_probe/impl_key12.patch`
  - `build/n2_ref_probe/probe_12bit_keyframes.py`
  - `build/n2_ref_probe/probe_12bit_keyframes.log`
  - `build/n2_ref_probe/cli_after_key12.log`
  - `build/n2_ref_probe/ctest_release_key12.log`
  - `build/n2_ref_probe/ctest_asan_key12.log`
  - `build/n2_ref_probe/fate_key12.log`

## 12-bit deblock on 4:4:4 and 4:2:2 keyframes

- `pipeline::applyDeblockToRecon10` takes a trailing `bitDepth` (default 10).
  It uses the live bit depth for `PickQParams.bitDepth`, the filter-level
  quant (`l15_rc::acQuantQtx(qindex, 0, bitDepth)`), `ctx.encoderBitDepth` and
  `loopFilterFrame(..., bitDepth, ...)`; the HBD deblock kernels and the
  filter-level formula already had 12-bit arms (`deblock_hbd.cpp`
  `signedCharClampHigh`, `deblock_driver.cpp` `pickFilterLevelByQ`).
- `keyframeDeblock10` passes `enc->cfg.bit_depth`; create now admits
  `--deblock` for 12-bit 4:4:4/4:2:2 and still refuses `--cdef`/`--restoration`
  with "12-bit CDEF/restoration are not wired yet (12-bit keyframes: deblock
  only)".
- RED: extended the "Checkpoint 1: 12-bit 4:4:4 and 4:2:2 keyframes" test
  with deblocked 128x128 2f cases and recon != unfiltered recon checks; against
  HEAD c54285c it failed at `tools/cli/tests/test_cli.cpp:3940`
  `REQUIRE_EQ(4, 0)` with "12-bit in-loop filters are not wired yet"
  (`build/n2_ref_probe/red_key12_deblock.log`).
- GREEN:
  - Focused 12-bit test: 1 case / 167 assertions.
  - Full `av1_cli_tests`: 70/70 cases, 950,903 assertions.
  - External probe `build/n2_ref_probe/probe_12bit_deblock.py`: 12 cases
    (4:4:4 and 4:2:2; 64x64 1f q200, 128x128 2f q100, 192x128 2x2 q200,
    176x144 q100, 40x48 q200, 72x64 q100, all with `--deblock`): enc=0 base=0
    dec=0 aom=0, filtered recon differs from the unfiltered recon, and
    FFmpeg/libdav1d and libaom-av1 decoded raw equal encoder recon on every
    case; ALL_OK=True.
  - FFmpeg acceptance adds `y444p12_deblock_64x64_q100.obu` and
    `y422p12_deblock_64x64_q100.obu`.
  - Full Release CTest 25/25 in 247.70 s; full Debug ASan CTest 25/25 in
    1001.05 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_key12_deblock.log`
  - `build/n2_ref_probe/green_key12_deblock.log`
  - `build/n2_ref_probe/probe_12bit_deblock.py`
  - `build/n2_ref_probe/probe_12bit_deblock.log`
  - `build/n2_ref_probe/cli_after_key12_deblock.log`
  - `build/n2_ref_probe/ctest_release_key12_deblock.log`
  - `build/n2_ref_probe/ctest_asan_key12_deblock.log`
  - `build/n2_ref_probe/fate_key12_deblock.log`

## 12-bit CDEF on 4:4:4 and 4:2:2 keyframes

- `pipeline::applyCdefToRecon10` takes a trailing `bitDepth` (default 10).
  It uses the live bit depth for `PickQpParams.bitDepth` (the CDEF strength
  pick reads `acQuantQtx(qIndex, 0, bitDepth) >> (bitDepth - 8)`) and for
  `ctx.encoderBitDepth`; the CDEF driver already derives
  `coeffShift = encoderBitDepth - 8` (4 at 12-bit), the constrain/direction/
  filter body already take 12-bit `uint16` samples through `cdefFilterBlock`,
  and the cdef MSE shift is `2 * coeffShift`.
- `keyframeCdef10` passes `enc->cfg.bit_depth`; create now admits `--cdef`
  and `--deblock --cdef` for 12-bit 4:4:4/4:2:2 and still refuses
  `--restoration` with "12-bit restoration is not wired yet (12-bit keyframes:
  deblock and CDEF only)".
- RED: extended the "Checkpoint 1: 12-bit 4:4:4 and 4:2:2 keyframes" test
  with `--cdef` and `--deblock --cdef` 128x128 2f cases and recon != unfiltered
  recon checks; against HEAD 0ef8349 it failed at
  `tools/cli/tests/test_cli.cpp:4024` `REQUIRE_EQ(4, 0)` with "12-bit
  CDEF/restoration are not wired yet (12-bit keyframes: deblock only)"
  (`build/n2_ref_probe/red_key12_cdef.log`).
- GREEN:
  - Focused 12-bit test: 1 case / 182 assertions.
  - Full `av1_cli_tests`: 70/70 cases, 950,918 assertions.
  - External probe `build/n2_ref_probe/probe_12bit_cdef.py`: 12 cases
    (4:4:4 and 4:2:2; 64x64 1f q100 CDEF, 128x128 2f q100 CDEF, 192x128 2x2
    q200 CDEF+deblock, 176x144 q100 CDEF+deblock, 40x48 q200 CDEF, 72x64 q100
    CDEF+deblock): enc=0 base=0 dec=0 aom=0, filtered recon differs from the
    unfiltered recon, and FFmpeg/libdav1d and libaom-av1 decoded raw equal
    encoder recon on every case; ALL_OK=True.
  - FFmpeg acceptance adds `y444p12_cdef_64x64_q100.obu` and
    `y422p12_cdef_64x64_q100.obu`.
  - Full Release CTest 25/25 in 247.88 s; full Debug ASan CTest 25/25 in
    1001.15 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_key12_cdef.log`
  - `build/n2_ref_probe/green_key12_cdef.log`
  - `build/n2_ref_probe/probe_12bit_cdef.py`
  - `build/n2_ref_probe/probe_12bit_cdef.log`
  - `build/n2_ref_probe/cli_after_key12_cdef.log`
  - `build/n2_ref_probe/ctest_release_key12_cdef.log`
  - `build/n2_ref_probe/ctest_asan_key12_cdef.log`
  - `build/n2_ref_probe/fate_key12_cdef.log`

## 12-bit restoration on 4:4:4 and 4:2:2 keyframes

- `restorationDriveFrameHighbd` takes a trailing `bitDepth` (default 10). The
  8-bit search downshift is `>> (bitDepth - 8)` (2 at 10-bit, 4 at 12-bit) and
  `cm.bitDepth` / `saverCm.bitDepth` carry the live bit depth into the highbd
  restoration apply. The restoration search and apply code already had 12-bit
  arms: `clipPixelHighbd` (8/10/12), `computeStatsHighbd` (bit_depth_divider
  16 at 12-bit), the 12-bit CDEF/highbd quant tables and the wiener/sgr highbd
  kernels are parameterized by bit depth.
- The two keyframe `restorationDriveFrameHighbd` call sites pass
  `enc->cfg.bit_depth`; create no longer refuses `--restoration` for 12-bit
  keyframes (only `gop_size > 1` low-delay P remains refused for 12-bit).
- RED: extended the "Checkpoint 1: 12-bit 4:4:4 and 4:2:2 keyframes" test with
  `--restoration` and `--deblock --cdef --restoration` 128x128 2f cases and
  recon != unfiltered recon checks; against HEAD 45978c6 it failed at
  `tools/cli/tests/test_cli.cpp:4026` `REQUIRE_EQ(4, 0)` with "12-bit
  restoration is not wired yet (12-bit keyframes: deblock and CDEF only)"
  (`build/n2_ref_probe/red_key12_restoration.log`).
- GREEN:
  - Focused 12-bit test: 1 case / 195 assertions.
  - Full `av1_cli_tests`: 70/70 cases, 950,931 assertions.
  - External probe `build/n2_ref_probe/probe_12bit_restoration.py`: 12 cases
    (4:4:4 and 4:2:2; 64x64 1f q100 restoration, 128x128 2f q100 restoration,
    192x128 2x2 q200 full chain, 176x144 q100 full chain, 40x48 q200
    restoration, 72x64 q100 full chain): enc=0 base=0 dec=0 aom=0, filtered
    recon differs from the unfiltered recon, and FFmpeg/libdav1d and libaom-av1
    decoded raw equal encoder recon on every case; ALL_OK=True.
  - FFmpeg acceptance adds `y444p12_restoration_64x64_q100.obu`,
    `y444p12_full_64x64_q100.obu`, `y422p12_restoration_64x64_q100.obu` and
    `y422p12_full_64x64_q100.obu`.
  - Full Release CTest 25/25 in 248.43 s; full Debug ASan CTest 25/25 in
    1005.44 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_key12_restoration.log`
  - `build/n2_ref_probe/green_key12_restoration.log`
  - `build/n2_ref_probe/probe_12bit_restoration.py`
  - `build/n2_ref_probe/probe_12bit_restoration.log`
  - `build/n2_ref_probe/cli_after_key12_restoration.log`
  - `build/n2_ref_probe/ctest_release_key12_restoration.log`
  - `build/n2_ref_probe/ctest_asan_key12_restoration.log`
  - `build/n2_ref_probe/fate_key12_restoration.log`

## 12-bit low-delay P for 4:4:4 and 4:2:2

- `emitHbdLosslessInter4x4TU` takes a trailing `bd` (default 10) and passes
  it to `iwht4x4_16AddHb` / `iwht4x4_1AddHb`. `encodeFrameInterZeroMvChromaHbd10Q`
  takes a trailing `bitDepth` (default 10); `bd = bitDepth` drives
  `buildQuantTablesBd(qindex, bd, qt)`, the highbd forward/inverse transforms
  of the TX_64X64 luma and TX_32X32 chroma TUs and the lossless WHT TUs.
- `LowDelayPEncoder` carries `int bitDepth` (`lowDelayPCreate` takes a trailing
  `int bitDepth = 10`). `lowDelayPEncodeFrame10` passes `enc->bitDepth` to the
  keyframe walk (first frame and pass-2), the zero-MV P leaf (first and pass-2),
  `applyDeblockToRecon10`, `applyCdefToRecon10` and
  `restorationDriveFrameHighbd`.
- The 10-bit low-delay P `StreamConfig` block sets
  `sc.encoderBitDepth = enc->bitDepth` and uses PROFESSIONAL profile for
  12-bit 4:4:4 (HIGH for 8/10-bit 4:4:4).
- `emitLowDelayFrame` routes `bit_depth >= 10` to the 16-bit low-delay P
  session; create no longer refuses `gop_size > 1` for 12-bit 4:4:4/4:2:2.
  12-bit 4:2:0/mono remains refused (12-bit keyframes admit 4:4:4/4:2:2 only).
- Bug caught by the external probe (first run: 16/16 cases dec != recon while
  both decoders agreed with each other): the 10-bit low-delay P StreamConfig
  still hardcoded `sc.encoderBitDepth = 10` and HIGH profile for 4:4:4, so the
  SPS described a 10-bit HIGH stream for 12-bit content. Setting
  `sc.encoderBitDepth = enc->bitDepth` and PROFESSIONAL profile for 12-bit
  4:4:4 fixed every case.
- RED: new test "Checkpoint 1: 12-bit low-delay P for 4:4:4 and 4:2:2";
  against HEAD ba1317e it failed at `tools/cli/tests/test_cli.cpp:4108`
  `REQUIRE_EQ(4, 0)` with "12-bit low-delay P is not wired yet"
  (`build/n2_ref_probe/red_key12_ldp.log`).
- GREEN:
  - Focused 12-bit low-delay P test: 1 case / 112 assertions.
  - Full `av1_cli_tests`: 71/71 cases, 951,040 assertions.
  - External probe `build/n2_ref_probe/probe_12bit_ldp.py`: 16 cases (4:4:4
    and 4:2:2; 64x64 4f gop4 lossless, 128x128 4f gop4 lossless, 192x128 4f
    gop4 3x2 lossless, 64x64 6f gop3 lossless, 64x64 4f gop4 q100, 128x128 4f
    gop4 full chain, 192x128 4f gop4 3x2 full chain, 64x64 6f gop3 full
    chain): enc=0 dec=0 aom=0; lossless recon == source, lossy recon !=
    source; FFmpeg/libdav1d and libaom-av1 decoded raw equal encoder recon on
    every case; ALL_OK=True.
  - FFmpeg acceptance adds `ldp444p12_lossless_4f.obu`,
    `ldp444p12_lossy_full_4f.obu`, `ldp422p12_lossless_4f.obu` and
    `ldp422p12_lossy_full_4f.obu`.
  - Full Release CTest 25/25 in 249.59 s; full Debug ASan CTest 25/25 in
    1022.30 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_key12_ldp.log`
  - `build/n2_ref_probe/green_key12_ldp.log`
  - `build/n2_ref_probe/probe_12bit_ldp.py`
  - `build/n2_ref_probe/probe_12bit_ldp.log`
  - `build/n2_ref_probe/cli_after_key12_ldp.log`
  - `build/n2_ref_probe/ctest_release_key12_ldp.log`
  - `build/n2_ref_probe/ctest_asan_key12_ldp.log`
  - `build/n2_ref_probe/fate_key12_ldp.log`

## 12-bit 4:2:0 keyframes

- y4m reader accepts `420p12` (2-byte little-endian samples, bitDepth 12,
  chroma 4:2:0); `mono12` remains an unsupported input.
- Stream writer: validateStream admits PROFESSIONAL profile (2) for 12-bit
  4:2:0, keeps MAIN profile for 8/10-bit 4:2:0, and refuses 12-bit monochrome.
  `makeStreamConfig` selects profile 2 for every 12-bit format.
- create admits 12-bit 4:2:0 keyframes (lossless/lossy, single-frame and
  all-intra multi-frame, single/multi-tile, generic grid with 16x16/8x8
  leaves) with deblock/CDEF/restoration; at that slice 12-bit 4:2:0
  low-delay P and 12-bit monochrome were refused with explicit messages
  (the 12-bit 4:2:0 low-delay P refusal is removed by the next section;
  12-bit monochrome remains refused).
- The HBD keyframe walker (`encodeFrameKeyframeGridHbd10Q`) and the
  bit-depth-threaded deblock/CDEF/restoration apply paths needed no further
  changes: they were already parameterized by `bd`/`bitDepth`.
- Fixed during the slice: the create bit-depth validation was tightened to
  exactly 8, 10 or 12. After `hbd10` became `bit_depth >= 10`, 11-bit and
  13-bit configs passed the old `bit_depth != 8 && !hbd10` check; the stale
  "bit_depth 11" bad-config case in the ABI create test caught it.
- RED: new test "Checkpoint 1: 12-bit 4:2:0 keyframes"; against HEAD 4549670
  it failed at `tools/cli/tests/test_cli.cpp:4102` `REQUIRE_EQ(3, 0)` with
  "y4m bit depth (420p12) is not supported"
  (`build/n2_ref_probe/red_key12_420.log`).
- GREEN:
  - Focused 12-bit 4:2:0 test: 1 case / 73 assertions.
  - Full `av1_cli_tests`: 72/72 cases, 951,119 assertions.
  - External probe `build/n2_ref_probe/probe_12bit_420.py`: 16 cases
    (64x64 1f lossless/q100, 128x128 2f q100, 192x128 2x2 q100, 176x144
    lossless/q100, 40x48 lossless/q100, 72x64 lossless/q100, 128x128 2f
    q200 deblock, 64x64 q100 CDEF, 64x64 q100 restoration, 128x128 2f q100
    full chain, 192x128 2x2 q100 full chain, 176x144 q100 full chain):
    enc=0 base=0 dec=0 aom=0 on every case, filtered recon differs from the
    unfiltered recon, and FFmpeg/libdav1d and libaom-av1 decoded raw equal
    encoder recon on every case; ALL_OK=True.
  - FFmpeg acceptance adds `y420p12_64x64_lossless.obu`,
    `y420p12_64x64_q100.obu` and `y420p12_full_64x64_q100.obu`.
  - Full Release CTest 25/25 in 250.75 s; full Debug ASan CTest 25/25 in
    1023.57 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_key12_420.log`
  - `build/n2_ref_probe/green_key12_420.log`
  - `build/n2_ref_probe/probe_12bit_420.py`
  - `build/n2_ref_probe/probe_12bit_420.log`
  - `build/n2_ref_probe/cli_after_key12_420.log`
  - `build/n2_ref_probe/ctest_release_key12_420.log`
  - `build/n2_ref_probe/ctest_asan_key12_420.log`
  - `build/n2_ref_probe/fate_key12_420.log`

## 12-bit 4:2:0 low-delay P

- `encodeHbd10InterLeaf` and its wrapper `encodeFrameInterHbd10Q` take a
  trailing `bitDepth` (default 10). `bd = bitDepth` drives
  `carrier.bit_depth`/`carrier.encoder_bit_depth` (the inter prediction
  carrier), `buildQuantTablesBd(qindex, bd, qt)`, the HBD TX_64X64/TX_32X32
  forward/inverse transforms, the lossless inter WHT (`emitHbdLosslessInter4x4TU`
  with `bd`) and the highbd residual reconstruction.
- The 4:2:0 branch of `lowDelayPEncodeFrame10` builds the 8-bit decision
  planes with `>> (enc->bitDepth - 8)` (2 at 10-bit, 4 at 12-bit) and passes
  `enc->bitDepth` to the first-frame and pass-2 `encodeFrameInterHbd10Q` calls.
  The P decision stays the named 8-bit-downshifted decision.
- The low-delay P driver StreamConfig selects PROFESSIONAL profile for every
  12-bit format (`sc.profile = (bitDepth == 12) ? 2 : (444 ? 1 : (422 ? 2 : 0))`).
  Without this, 12-bit 4:2:0 selected MAIN profile with encoderBitDepth 12 and
  frame assembly failed (`low-delay P frame encode failed (rc=-4)`).
- create no longer refuses `gop_size > 1` for 12-bit 4:2:0; 12-bit monochrome
  remains refused.
- RED: new test "Checkpoint 1: 12-bit 4:2:0 low-delay P"; against HEAD 0032789
  it failed at `tools/cli/tests/test_cli.cpp:4192` `REQUIRE_EQ(4, 0)` with
  "12-bit 4:2:0 low-delay P is not wired yet (12-bit 4:2:0 keyframes only)"
  (`build/n2_ref_probe/red_key12_420_ldp.log`).
- GREEN:
  - Focused 12-bit 4:2:0 low-delay P test: 1 case / 42 assertions.
  - Full `av1_cli_tests`: 73/73 cases, 951,158 assertions.
  - External probe `build/n2_ref_probe/probe_12bit_420_ldp.py`: 7 cases
    (64x64 4f gop4 lossless, 128x128 4f gop4 lossless, 64x64 4f gop4 q100,
    128x128 4f gop4 full chain, 192x128 4f gop4 3x2 full chain, 64x64 6f gop3
    full chain, 128x128 8f gop4 full chain): enc=0 dec=0 aom=0; lossless recon
    == source, lossy recon != source; FFmpeg/libdav1d and libaom-av1 decoded
    raw equal encoder recon on every case; ALL_OK=True.
  - FFmpeg acceptance adds `ldp420p12_lossless_4f.obu` and
    `ldp420p12_lossy_full_4f.obu`.
  - Full Release CTest 25/25 in 252.04 s; full Debug ASan CTest 25/25 in
    1032.15 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_key12_420_ldp.log`
  - `build/n2_ref_probe/green_key12_420_ldp.log`
  - `build/n2_ref_probe/probe_12bit_420_ldp.py`
  - `build/n2_ref_probe/probe_12bit_420_ldp.log`
  - `build/n2_ref_probe/cli_after_key12_420_ldp.log`
  - `build/n2_ref_probe/ctest_release_key12_420_ldp.log`
  - `build/n2_ref_probe/ctest_asan_key12_420_ldp.log`
  - `build/n2_ref_probe/fate_key12_420_ldp.log`

## 12-bit monochrome keyframes and low-delay P

- y4m reader accepts `mono12` (2-byte little-endian luma samples, bitDepth 12,
  chroma tag "mono12"); the 12-bit monochrome refusal in validateStream and
  create is removed.
- `makeStreamConfig` already selects PROFESSIONAL profile for every 12-bit
  format; `buildSeqHeader` carries the monochrome flag and the color writer
  returns before any profile subsampling assert, so profile 2 monochrome
  sequence headers decode in FFmpeg/libdav1d and libaom-av1.
- The HBD keyframe walker and the 4:2:0/mono low-delay P branch already
  handled monochrome plane counts; with the bit-depth threading from the
  12-bit 4:2:0 slices they encode 12-bit monochrome keyframes and low-delay P
  with deblock/CDEF/restoration. No further production-code change was needed
  beyond admission.
- RED: new test "Checkpoint 1: 12-bit monochrome keyframes and low-delay P";
  against HEAD 4008627 it failed at `tools/cli/tests/test_cli.cpp:4265`
  `REQUIRE_EQ(3, 0)` with "y4m bit depth (mono12) is not supported"
  (`build/n2_ref_probe/red_mono12.log`).
- GREEN:
  - Focused 12-bit monochrome test: 1 case / 105 assertions.
  - Full `av1_cli_tests`: 74/74 cases, 951,267 assertions.
  - External probe `build/n2_ref_probe/probe_mono12.py`: 18 cases (64x64 1f
    lossless/q100, 128x128 2f q100, 192x128 2x2 q100, 176x144 lossless/q100,
    40x48 lossless, 72x64 lossless, 128x128 2f q200 deblock, 64x64 q100 CDEF,
    64x64 q100 restoration, 128x128 2f q100 full chain, 176x144 q100 full
    chain, 64x64 4f gop4 lossless, 128x128 4f gop4 lossless, 64x64 4f gop4
    q100, 128x128 4f gop4 full chain, 64x64 6f gop3 full chain): enc=0 base=0
    dec=0 aom=0 on every case; lossless recon == source, lossy recon !=
    source; filtered recon differs from unfiltered recon; FFmpeg/libdav1d and
    libaom-av1 decoded raw equal encoder recon on every case; ALL_OK=True.
  - FFmpeg acceptance adds `ymono12_64x64_lossless.obu`,
    `ymono12_full_64x64_q100.obu`, `ldpmono12_lossless_4f.obu` and
    `ldpmono12_lossy_full_4f.obu`.
  - Full Release CTest 25/25 in 252.31 s; full Debug ASan CTest 25/25 in
    1037.91 s; FATE PASS 32 / FAIL 0.
- Evidence files:
  - `build/n2_ref_probe/red_mono12.log`
  - `build/n2_ref_probe/green_mono12.log`
  - `build/n2_ref_probe/probe_mono12.py`
  - `build/n2_ref_probe/probe_mono12.log`
  - `build/n2_ref_probe/cli_after_mono12.log`
  - `build/n2_ref_probe/ctest_release_mono12.log`
  - `build/n2_ref_probe/ctest_asan_mono12.log`
  - `build/n2_ref_probe/fate_mono12.log`

## Bounded every-size / lossless / multi-frame decoder-verified matrix (2026-12-30)

Instrument: `tools/probe_size_matrix.py` (committed). For every case it encodes
with `av1_gpu_cli`, decodes the stream with FFmpeg/libdav1d and with
libaom-av1, and requires decoded raw == encoder recon, lossless recon == source,
lossy recon != source, and matching byte length. All cases below passed
(0 failures); the script removes artifacts for passing cases and keeps them
under `build/n2_ref_probe/size_matrix/` only for failures.

| Matrix | Formats | Shapes / frames | Cases | Time |
|---|---|---|---|---|
| Keyframes, lossless + q100 | all 12: 420/mono/444/422 x 8/10/12-bit | every (w,h) in {8,16,...,128}^2 (256 shapes), 1 frame | 6,144 | 827.8 s |
| All-intra multi-frame, lossless + q100 | all 12 | every (w,h) multiple of 16 up to 128 (64 shapes), 2 frames | 1,536 | 223.6 s |
| Low-delay P, lossless + q100 full chain | all 12 | 14 64-multiple shapes (64x64, 128x64, 64x128, 128x128, 192x128, 128x192, 192x192, 256x128, 128x256, 256x192, 192x256, 256x256, 320x256, 384x256), 4 frames gop 4 | 336 | 142.9 s |
| Multi-tile keyframes, lossless + q100, `--tiles 2x2` | all 12 | 128x128, 192x128, 256x128, 256x256, 176x144, 200x136, 320x240 | 168 | 30.4 s |
| Multi-tile keyframes, lossless + q100, `--tiles 3x2` | all 12 | 192x128, 384x256, 320x192 | 72 | 13.6 s |
| Thin / 4096-extent edge keyframes, lossless + q100 | all 12 | 8x8, 8x16, 16x8, 8x4096, 4096x8, 16x4096, 4096x16 | 168 | 28.7 s |
| Large keyframes, lossless + q100 | 10 formats: 8-bit 420/444/422/mono, 10-bit 420/444, 12-bit 420/444/422/mono | 64x4096, 4096x64, 1024x64, 64x1024, 1024x576, 1280x720 | 120 | 56.3 s |
| **Total** | | | **8,544** | **1,323.3 s** |

Notes and coverage boundaries:

- The exhaustive keyframe grid is 16x16 shapes, covering every partial-edge
  leaf pattern (8x8, 16x16, 32x32, odd multiples of 8, mixed rows/cols) across
  all 12 format/depth combinations at both lossless and q100.
- The keyframe matrices are unfiltered; the deblock/CDEF/restoration chain is
  covered by the per-slice probes above and by the low-delay P full-chain
  matrix.
- Shapes above 128 are sampled (thin 4096-extent shapes, 1024x576, 1280x720),
  not exhaustively enumerated; 4096x4096 is not exercised by this instrument.
- Multi-frame depth is 2 frames for the all-intra matrix and 4 frames gop 4 for
  the P matrix; longer runs (up to 8 frames, gop 3/4) are covered by the
  per-slice probes.
- `--tiles 3x2` on 256x128 is refused with "--tiles 3x2 does not match the
  frame's uniform 4x2 tile grid", which is the expected tile-config validation
  (that frame's uniform grid is 4x2).
- An exhaustive proof over every shape 129..4096, every filter combination and
  every frame count remains open; see the remaining-limits statement in
  `docs/project_status.md`.
- Evidence logs:
  `build/n2_ref_probe/size_keyframes.log`,
  `build/n2_ref_probe/size_multiframe.log`,
  `build/n2_ref_probe/size_ldp.log`,
  `build/n2_ref_probe/size_multitile.log`,
  `build/n2_ref_probe/size_multitile3x2.log`,
  `build/n2_ref_probe/size_edges.log`,
  `build/n2_ref_probe/size_large.log`,
  `build/n2_ref_probe/size_toolcheck.log`.

### Bounded size-matrix proof, part 2 (2026-12-30)

The same committed instrument (`tools/probe_size_matrix.py`, extended with
`--mindim` and `--filter-set`) was run over the remaining matrix boundaries.
All cases below passed (0 failures; decoded raw == encoder recon from both
FFmpeg/libdav1d and libaom-av1, lossless recon == source, lossy recon !=
source, matching byte length):

| Matrix | Formats | Shapes / frames / flags | Cases | Time |
|---|---|---|---|---|
| Filtered keyframes, full chain (`--deblock --cdef --restoration`), lossless + q100 | all 12 | every (w,h) multiple of 16 up to 128 (64 shapes), 1 frame | 1,536 | 230.1 s |
| Single-filter keyframes, lossless + q100: deblock only | all 12 | 64x64, 128x128, 176x144, 192x128 | 96 | 16.7 s |
| Single-filter keyframes, lossless + q100: CDEF only | all 12 | 64x64, 128x128, 176x144, 192x128 | 96 | 16.5 s |
| Single-filter keyframes, lossless + q100: restoration only | all 12 | 64x64, 128x128, 176x144, 192x128 | 96 | 17.6 s |
| Exhaustive keyframes, lossless + q100 | 6: 420_8, 444_8, 422_8, 420_10, 444_12, 422_12 | every (w,h) in {136,144,...,256}^2 (256 shapes), 1 frame | 3,072 | 539.1 s |
| All-intra multi-frame, lossless + q100 | all 12 | 64x64, 128x128, 192x128, 256x256, 4 frames | 96 | 22.9 s |
| Low-delay P, lossless + q100 full chain, 8 frames gop 4 | all 12 | 64x64, 128x128, 192x128, 256x256 | 96 | 54.4 s |
| Low-delay P, lossless + q100 full chain, 8 frames gop 3 | all 12 | 64x64, 128x128 | 48 | 15.4 s |
| **Part 2 total** | | | **5,136** | **912.7 s** |

Cumulative bounded matrix (part 1 + part 2): **13,680 cases, 0 failures**.

Updated coverage boundaries:

- Exhaustive shape grids now cover every width/height multiple of 8 in
  8..128 for all 12 format/depth combinations (keyframes, lossless + q100)
  and in 136..256 for 6 formats (420_8/10, 444_8/12, 422_8/12).
- Keyframe filters: full chain over all 16-multiple shapes up to 128 for all
  12 formats; single filters (deblock, CDEF, restoration) on 64x64, 128x128,
  176x144 and 192x128 for all 12 formats.
- Multi-frame depth exercised: 2 frames (all-intra, 16-multiple grid), 4 frames
  (all-intra and gop4 P), 8 frames gop4 and gop3 P (full chain).
- Still open: exhaustive shape coverage for 264..4096 (sampled by the part-1
  thin/4096-extent and large-shape matrices); 4096x4096 is not run; no matrix
  beyond 8 frames; single-filter matrices cover 4 shapes only.
- Evidence logs: `build/n2_ref_probe/size2_filtered.log`,
  `build/n2_ref_probe/size2_only_deblock.log`,
  `build/n2_ref_probe/size2_only_cdef.log`,
  `build/n2_ref_probe/size2_only_restoration.log`,
  `build/n2_ref_probe/size2_136_256.log`,
  `build/n2_ref_probe/size2_ai4f.log`,
  `build/n2_ref_probe/size2_p8f_gop4.log`,
  `build/n2_ref_probe/size2_p8f_gop3.log`.

## Full high-bit-depth restoration search for 10-bit and 12-bit (2026-12-30)

The pinned reference's normal build (`RTC_BUILD 0`) sets
`CONFIG_ENABLE_HIGH_BIT_DEPTH 1` (EbConfigMacros.h), so its restoration search
runs the highbd branches: `svt_av1_compute_stats_highbd`, the highbd pixel
projection error, the `svt_aom_highbd_get_*_sse_part` extractors and the
highbd trial filtering. Earlier port slices had left those branches unwired and
ran the search on 8-bit downshifted planes. This slice wires them:

- `getPixelProjError` (restoration_pick.cpp): `use_highbitdepth` now selects
  `highbdPixelProjError` on the real uint16 planes; the lowbd path stays for
  8-bit.
- `searchWienerSeg`: `cm->useHighbd` selects `computeStatsHighbd(..., bitDepth)`
  with the 10/12-bit divider.
- `searchSgrprojSeg`: highbd unit offsets are computed in uint16 element units
  (the port's real-address convention) instead of byte offsets.
- `driveSsePartHighbd`: the highbd strided SSE walker threaded through
  `pcs.ssePart`.
- `tryRestorationUnitSeg`: passes `convolve::wienerConvolveAddSrcHighbd` as the
  highbd convolve wall for trial Wiener filtering.
- `restorationSearchFrameHbd` + `restorationDriveFrameHighbd`: the search runs
  on bordered uint16 copies of the real recon/input planes with
  `cm.useHighbd = 1`, `cm.bitDepth = bitDepth`, then applies the selected
  coefficients to the real planes as before. The 8-bit `restorationDriveFrame`
  path is unchanged.

- RED: two new tests in `src/l10_filters/tests/test_restoration_savers.cpp`
  against the pre-implementation tree (`restoration_pick.cpp` reverted via
  `build/n2_ref_probe/impl_hbd_restoration_search.patch`): "HBD restoration
  search: getPixelProjError uses the highbd projection error" failed with
  `CHECK( got == hi )` (7849895 vs 416) and `CHECK( got != lo )` (7849895 ==
  7849895); "HBD restoration search: restorationDriveFrameHighbd searches the
  real bit-depth planes" failed with `CHECK( differs )` false (the old drive
  returned the downshifted 8-bit selection). Log:
  `build/n2_ref_probe/red_hbd_restoration_search.log`.
- GREEN:
  - Focused l10 tests: 2 cases / 7 assertions.
  - Existing highbd restoration/filter probes re-run with the new search, all
    `dec == recon` from FFmpeg/libdav1d and libaom-av1: 12-bit restoration
    probe 12/12 (`probe_12bit_restoration_hbdsearch.log`), 10-bit keyframe/P
    restoration probes (`probe_hbd_rest.log`, `probe_hbd_rest_long.log`,
    `probe_hbd_ldp_filters.log`), 4:4:4/4:2:2 restoration
    (`probe_444_restoration.py`, `probe_422_restoration.py`), 12-bit 4:2:0 and
    monochrome low-delay P full chain (`probe_12bit_420_ldp.py`,
    `probe_mono12.py`): ALL_OK. Old-vs-new 12-bit streams differ, confirming
    the search selection changed.
  - Full Release CTest 25/25 in 252.41 s; full Debug ASan CTest 25/25 in
    1054.74 s; FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_hbd_restoration_search.log`,
  `build/n2_ref_probe/green_hbd_restoration_search.log`,
  `build/n2_ref_probe/probe_12bit_restoration_hbdsearch.log`,
  `build/n2_ref_probe/impl_hbd_restoration_search.patch`.

## High-bit-depth low-delay P decision, slice 1: HBD candidate re-rank for 4:2:0/mono (2026-12-31)

The pinned reference's hierarchical/full-pel motion estimation has no
high-bit-depth path (`me_context.h`, `motion_estimation.c`, `me_process.c`); it
searches 8-bit pictures even for HBD content. The reference's HBD switch is the
mode-decision arm (`SVT_EFFECTIVE_HBD_MD` in `mode_decision.c`: `input_frame16bit`
as the uint16 source, the high-bit-depth lambda and highbd distortion). This
slice lands the decision half of that twin for the 64x64 low-delay P leaf while
keeping the 8-bit mechanical front-end:

- `InterHbdRerankInput` / `InterHbdRerankResult` / `chooseInterHbdCandidate`
  (`src/l6_pipeline/inter_decision.h/.cpp`): every injected candidate of the
  8-bit decision trace is re-predicted on the real high-bit-depth reference
  planes through the landed prediction wall (`cl::InterPredictionFn`, supplied
  by l19 as `l19_encoder::interPredictAdapter`) with the same carrier geometry
  `encodeHbd10InterLeaf` uses (64x64 luma / 32x32 4:2:0 chroma, element
  strides, widened bit depth, EIGHTAP_REGULAR). Distortion is the real uint16
  SSE over luma plus both chroma planes (monochrome: luma only). Candidate cost
  is `RDCOST(full_lambda_md[1], totalRate, hbdSse)`, using the candidate's
  8-bit full-RD total rate as the rate proxy, with strict-< argmin in injection
  order. Compound, inter-intra, warped and OBMC candidates are not wired into
  the HBD wall and keep the max sentinel, so only the simple single-reference
  candidates the 4:2:0/mono P cell injects are decidable.
- `interDecisionLambdas` (same files): the `av1LambdaAssignMd` pair for the
  ENC_MR base-inter decision cell; `configureFullRd` now shares the extracted
  `makeDecisionMdCfgOut` / `assignDecisionLambdas` helpers. Measured at qindex
  100: `full_lambda_md[0] = 33,847` and `full_lambda_md[1] = 511,088`.
- `lowDelayPEncodeFrame10` 4:2:0/mono branch
  (`src/l19_encoder/forced_inter_driver.cpp`): after the 8-bit decision and the
  real high-bit-depth reference tile are built, the trace is re-ranked on
  `srcYT`/`refYc` (and the chroma planes when not monochrome) with the live
  `enc->bitDepth` (10 or 12). The winner's mode/MV/ref/predmv/drl fields
  replace the 8-bit winner on the emitted `ClBlk` (stored in `tileDecisions`,
  so pass-2 uses it too).
- Tests (`src/l19_encoder/tests/test_forced_inter_driver.cpp`), four new cases:
  "HBD re-rank: zero-MV candidate is an exact reference copy on real uint16
  planes"; "HBD re-rank: selects on the real high-bit-depth planes, not the
  8-bit downshift" (10-bit and 12-bit: the 8-bit downshift is flat, the low
  bits decide); "HBD re-rank: chroma planes take part in the high-bit-depth
  cost"; "interDecisionLambdas: the high-bit-depth decision lambda is
  full_lambda_md[1]".

NAMED DEVIATION (remaining part of steering item 1): the HBD decision is the
candidate re-rank above. The full-RD stage (MDS1..MDS3 /
`productFullModeDecision` and the quant/tx chain) still runs on the 8-bit
downshifted buffers; the rate term is the 8-bit full-RD total rate; and the
ME/injection front-end stays 8-bit as in the reference. Wiring the full-RD
stage on uint16 planes remains open.

- RED: four new tests in `test_forced_inter_driver.cpp` referencing the new API;
  the l19 test build failed with C2039/C3861 (`InterHbdRerankInput`,
  `chooseInterHbdCandidate`, `interDecisionLambdas` not members of `pipeline`).
  Log: `build/n2_ref_probe/red_hbd_rerank_build.log`.
- GREEN:
  - Focused l19 tests: 4 cases / 22 assertions; full l19 suite 37/37 cases,
    145,236 assertions (`build/n2_ref_probe/l19_after_hbd_rerank.log`).
  - `probe_hbd_rerank_diff.py` (pre-slice CLI vs new CLI): 12 cases, 10-bit and
    12-bit 4:2:0 and monochrome, 64x64/128x128, 4/8 frames, plain and full
    filter chain. Old and new streams both decode to their own encoder recon
    with FFmpeg/libdav1d; 8 cases differ old-vs-new (10-bit 420/mono checker
    and all 12-bit cases), proving the decision changed. libaom-av1 also
    decodes the new 10-bit checker streams to the encoder recon. Log:
    `build/n2_ref_probe/probe_hbd_rerank_diff.log`.
  - `probe_hbd_ldp_filters.py` ALL_OK; `probe_12bit_420_ldp.py` ALL_OK;
    `probe_mono12.py` ALL_OK; `probe_ldp_hbd_chroma.py` ALL_OK;
    `probe_12bit_420.py` ALL_OK; `probe_hbd_rest.py`, `probe_hbd_rest_long.py`
    and `probe_mono_rest.py` ALL_OK; the 10-bit and monochrome probe batch
    (`build/n2_ref_probe/probe_hbd_batch_after_rerank.log`) all decoded to
    encoder recon.
  - Full Release CTest 25/25 in 265.25 s; full Debug ASan CTest 25/25 in
    1071.18 s; GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_hbd_rerank_build.log`,
  `build/n2_ref_probe/l19_after_hbd_rerank.log`,
  `build/n2_ref_probe/probe_hbd_rerank_diff.log`,
  `build/n2_ref_probe/probe_hbd_batch_after_rerank.log`.

## High-bit-depth low-delay P decision, slice 2: lossy HBD reconstruction distortion and coefficient-bit scoring (2026-12-31)

Slice 1 scored the HBD re-rank on prediction SSE with the candidate's 8-bit
full-RD total rate as the rate proxy. This slice replaces both terms for lossy
`qindex > 0` with the real high-bit-depth fixed-emission chain the HBD inter
leaf writes (`encodeHbd10InterLeaf`):

- `evaluateHbdLossy` (`src/l6_pipeline/inter_decision.cpp`): per candidate, on
  the real uint16 prediction/source planes: HBD forward transform
  `highbdFwdTxfmHb` (TX_64X64 DCT_DCT luma compacted to the 32x32 token domain;
  TX_32X32 DCT_DCT chroma), `quantizeFpHb` with `buildQuantTablesBd(qindex,
  bitDepth)` and the default 32x32 scan, inverse transform on the prediction
  (`invTxfm2dAddHb64x64` / `invTxfm2dAddHb32x32`) for the reconstruction SSE
  over luma and both chroma planes, and the `txbEstimateCoeffBits`
  coefficient-bit estimate over the default inter rate tables
  (`buildDefaultInterRateTables(qindex, allowHighPrecisionMv)`). Candidate cost
  = `RDCOST(full_lambda_md[1], fastLumaRate + coeffBits, reconSse)`. The
  intermediate buffers live in a heap `HbdLossyScratch` (~60 KB off-stack).
- `InterHbdRerankInput` gains `qindex` and `allowHighPrecisionMv`;
  `InterHbdRerankResult` gains `candHbdRate`. `qindex == 0` (lossless) keeps
  the slice-1 prediction-SSE scoring with the 8-bit full-RD total rate (the
  emitter writes lossless 4x4 WHT TUs there; named deviation).
- `lowDelayPEncodeFrame10` passes `baseQIdx` and `allowHighPrecisionMv = 1` to
  the re-rank.
- New test "HBD re-rank: lossy scoring uses HBD reconstruction distortion and
  coefficient bits" (10-bit and 12-bit): an independent oracle of the fixed
  emission chain on a flat residual (transform, quantizeFpHb, inverse) pins
  `candHbdSse` to the reconstruction SSE, checks it is far below the prediction
  SSE, checks the rate exceeds the header fast rate, and checks the cost
  composition and chosen cost.

NAMED DEVIATION (remaining): the candidate set, ME and injection are still the
8-bit front-end; the 8-bit full-RD stage still runs to build the trace and the
candidate set (its total rate is only used for lossless); the HBD scoring
evaluates the fixed emission TX (TX_64X64 DCT_DCT luma + TX_32X32 DCT_DCT
chroma, skip = 0) rather than the reference's MDS1..MDS3 HBD TX-mode search;
lossless `qindex == 0` keeps prediction-SSE scoring.

- RED: new test failed to compile on the pre-implementation tree:
  `test_forced_inter_driver.cpp(1149,12): error C2039: 'qindex': is not a
  member of 'pipeline::InterHbdRerankInput'` and the same for
  `allowHighPrecisionMv` and `candHbdRate`. Log:
  `build/n2_ref_probe/red_hbd_rerank_rate_build.log`.
- GREEN:
  - Focused l19 tests: 5 cases / 38 assertions; full l19 suite 38/38 cases,
    145,252 assertions (`build/n2_ref_probe/l19_after_hbd_rerank_rate.log`).
  - `probe_hbd_rerank_diff.py` slice 1 vs slice 2: 12 cases (10/12-bit 4:2:0
    and monochrome, 64x64/128x128, 4/8 frames, plain and full filter chain);
    all decode exactly to their own encoder recon with FFmpeg/libdav1d; 6 cases
    differ old-vs-new (`ldp10_420_128_4f_checker_full` and all five 12-bit
    cases). Log: `build/n2_ref_probe/probe_hbd_rerank_diff_slice2.log`.
  - qp50/qp100/qp200 probes for 10/12-bit 4:2:0 and monochrome low-delay P
    (deblock/CDEF/restoration at qp200) all decode exactly to encoder recon:
    `build/n2_ref_probe/probe_hbd_rerank_qindex.log`.
  - Re-run HBD probes ALL_OK: `probe_hbd_ldp_filters.py`,
    `probe_12bit_420_ldp.py`, `probe_mono12.py`, `probe_ldp_hbd_chroma.py`,
    `probe_12bit_420.py`, `probe_hbd_rest.py`, `probe_hbd_rest_long.py`,
    `probe_hbd_mono_mt.py` and the 10-bit low-delay P probes
    (`build/n2_ref_probe/probe_hbd_batch_after_rerank_rate.log`).
  - Full Release CTest 25/25 in 267.77 s; full Debug ASan CTest 25/25 in
    1071.02 s; GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_hbd_rerank_rate_build.log`,
  `build/n2_ref_probe/l19_after_hbd_rerank_rate.log`,
  `build/n2_ref_probe/probe_hbd_rerank_diff_slice2.log`,
  `build/n2_ref_probe/probe_hbd_rerank_qindex.log`,
  `build/n2_ref_probe/probe_hbd_batch_after_rerank_rate.log`.
- Stack fix found during the gate run: with the lossy scoring scratch and
  candidate prediction planes on the stack, the in-process CLI test
  `CDEF-4d R4b-2: CLI --restoration changes the stream + recon; refusals`
  crashed with a 1 MB stack overflow on its 10-bit low-delay P multi-tile
  restoration encode (the standalone CLI exited 0; the test harness stack
  is deeper). Moving the prediction planes, the 32x32 scan and the lossy
  scoring chain into the heap `HbdRerankScratch` (~75 KB) fixed the crash;
  the focused and full l19 suites, GATE and FATE were re-run on the fixed
  code and the full CTest gates below are from the fixed code.

## Searched 4:4:4/4:2:2 low-delay P leaf (steering item 3, slice 1) (2026-12-31)

The 4:4:4/4:2:2 low-delay P leaf was a simplified zero-MV LAST leaf
(`encodeFrameInterZeroMvChromaQ` / `encodeFrameInterZeroMvChromaHbd10Q`). This
slice replaces it with a searched P leaf for 8-bit and HBD (10/12-bit):

- `src/l19_encoder/inter_prediction_adapter.cpp`: the simple single-reference
  chroma arm now uses `a.subsampling_x/y` and `ROUND_UV(origin) >> ssX/ssY`
  instead of the hardcoded 4:2:0 (1,1). Supported subsampling is 4:2:0 (1,1,
  unchanged), 4:2:2 (1,0) and 4:4:4 (0,0); the existing legacy a3 arm is
  unchanged. The prediction unit test pins luma + both chroma planes for
  4:4:4 (+1 luma px MV) and 4:2:2 (+2 luma px MV = +1 chroma px).
- `src/l6_pipeline/pipeline.h/.cpp`: `predictInterSearchedChroma` builds the
  searched 64x64 4:4:4/4:2:2 prediction through the prediction wall
  (subsampling, ref/recon strides, HBD is16bit and bit depth).
  `encodeFrameInterZeroMvChromaQ` gains trailing
  `searchedDecision` + `interPredictionFn`; `encodeFrameInterZeroMvChromaHbd10Q`
  gains the same plus explicit reference plane strides (element units) so the
  driver can pass padded uint16 references. When searched, both emit the
  searched mode/MV/predmv/DRL symbols and the residual chain (lossless WHT or
  TX_64X64/TX_32X32 DCT_DCT chroma TUs, restoration block) is unchanged. Zero-MV
  callers keep the old path byte-identical.
- `src/l19_encoder/forced_inter_driver.cpp`:
  - 8-bit 4:4:4/4:2:2 P: build a 4:2:0 chroma proxy (2x2 average for 4:4:4, 1x2
    vertical average for 4:2:2) from the real chroma, run
    `decideInterBlock64` on the real luma tile + proxy chroma, and emit the
    searched leaf on the real 4:4:4/4:2:2 planes at the decided mode/MV.
  - 10/12-bit 4:4:4/4:2:2 P: build 8-bit downshifted luma + proxy chroma
    planes, run `decideInterBlock64`, build padded real uint16 reference planes
    (kF1Border), and emit the searched HBD leaf with real-format HBD prediction
    and residual at the decided mode/MV.
  - restoration pass-2 re-emits from the stored `tileDecisions` through the
    searched emitter instead of the zero-MV one.
- Tests (`src/l19_encoder/tests/test_forced_inter_driver.cpp`):
  "4:4:4/4:2:2 inter prediction: searched MV predicts luma and chroma at real
  subsampling" and "4:4:4/4:2:2 searched inter leaf: searched-MV prediction and
  lossless residual" (searched NEWMV prediction equals the source on luma and
  both chroma planes, lossless residual zero, recon == source).

NAMED DEVIATION (remaining for item 3): the searched decision still uses the
4:2:0-proxy chroma geometry (8-bit) and an 8-bit downshifted decision (HBD);
the chroma distortion/rate inside the decision are proxy values, not
full-resolution 4:4:4/4:2:2. Prediction, symbols and residual coding use the
real chroma format and the searched mode/MV. A full-resolution 4:4:4/4:2:2
decision geometry (and HBD re-rank for those formats) remains open.

- RED: the adapter test failed on the pre-implementation adapter with 8,155 of
  20,480 assertions failing for 4:4:4 chroma (`CHECK( recU.at(c,r) == pat(...) )`
  values 46 == 49 etc.), because the chroma arm hardcoded 4:2:0 subsampling.
  Log: `build/n2_ref_probe/red_chroma_pred.log`.
- GREEN:
  - Focused l19 tests: 2 cases / 40,962 assertions; full l19 suite 40/40 cases,
    186,214 assertions (`build/n2_ref_probe/l19_after_chroma_search.log`).
  - `probe_ldp_chroma_search.py` (zero-MV slice-1 CLI vs searched CLI): 12 cases
    (8-bit 4:4:4/4:2:2 lossless, lossy, full filter chain, 128x128 and 192x128
    3x2; 10-bit and 12-bit 4:4:4/4:2:2); all old and new streams decode to their
    own encoder recon with FFmpeg/libdav1d, and all 12 streams differ
    old-vs-new, proving the searched leaf changed the decisions.
  - `probe_ldp_hbd_chroma.py` ALL_OK and `probe_12bit_ldp.py` ALL_OK;
    `probe_ldp_chroma_search.py` ALL_OK.
  - CLI test "Checkpoint 1: low-delay P 4:4:4 and 4:2:2 (8-bit and 10-bit)"
    passed 1 case / 188 assertions.
  - Full Release CTest 25/25 in 269.99 s; full Debug ASan CTest 25/25 in
    1091.29 s; GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_chroma_pred.log`,
  `build/n2_ref_probe/green_chroma_search_tests.log`,
  `build/n2_ref_probe/l19_after_chroma_search.log`,
  `build/n2_ref_probe/probe_ldp_chroma_search.log`,
  `build/n2_ref_probe/probe_ldp_chroma_after_search.log`.

## HBD 4:4:4/4:2:2 low-delay P re-rank on the real planes (steering item 3, slice 2) (2026-12-31)

For 10/12-bit 4:4:4/4:2:2 low-delay P the searched leaf already used the proxy
decision's mode/MV. This slice replaces the proxy-only selection with the same
real-plane HBD candidate re-rank used for 4:2:0/mono:

- `InterHbdRerankInput` gains `chroma444` and `chroma422`.
  `evaluateHbdCandidate` builds the prediction args manually with the real
  subsampling (4:4:4 0/0, 4:2:2 1/0, 4:2:0 1/1) and chroma dimensions (64x64 /
  32x64 / 32x32), and measures prediction SSE over every real chroma sample.
- `evaluateHbdLossy` scores the chroma planes per TX_32X32 DCT_DCT TU (four per
  64x64 4:4:4 plane, two per 32x64 4:2:2 plane, one per 32x32 4:2:0 plane):
  forward transform, `quantizeFpHb`, inverse transform on the prediction for
  the reconstruction SSE, and `txbEstimateCoeffBits` per TU; luma stays
  TX_64X64 DCT_DCT (32x32 token domain) as in slice 2.
- `lowDelayPEncodeFrame10`'s 10/12-bit 4:4:4/4:2:2 P branch now calls
  `chooseInterHbdCandidate` on the real uint16 src/ref planes after the proxy
  decision, using `full_lambda_md[1]`, `qindex = baseQIdx`,
  `allowHighPrecisionMv = 1` and the real chroma format; the winning
  mode/MV/ref/predmv/DRL replace the proxy winner on the emitted `ClBlk`
  (`tileDecisions` updated, so restoration pass-2 uses it). Lossy qindex > 0
  uses HBD reconstruction SSE + coefficient bits; lossless qindex == 0 keeps
  the prediction-SSE re-rank with the 8-bit full-RD total rate (named
  deviation).
- Tests (`src/l19_encoder/tests/test_forced_inter_driver.cpp`): "HBD re-rank:
  4:4:4/4:2:2 candidates are scored on all real chroma samples" (two candidates
  where flat 8-bit chroma and a shifted real chroma decide) and "HBD re-rank:
  4:4:4/4:2:2 lossy chroma reconstruction uses every TX_32X32 chroma TU" (a
  flat-residual per-TU reconstruction oracle for 10-bit and 12-bit, 4:4:4 and
  4:2:2).

NAMED DEVIATION (remaining for item 3): the candidate set still comes from the
8-bit downshifted 4:2:0-proxy decision (ME/injection/full-RD front-end); the
HBD re-rank evaluates the real 4:4:4/4:2:2 planes on the fixed emission chain.
For 8-bit 4:4:4/4:2:2 the decision is still the 4:2:0 chroma proxy (no
real-plane re-rank yet). Full-resolution decision geometry remains open.

- RED: two new tests failed to compile on the pre-implementation header:
  `test_forced_inter_driver.cpp(1396,12): error C2039: 'chroma444': is not a
  member of 'pipeline::InterHbdRerankInput'` (and `chroma422` at :1397,12 and
  :1490-1491). Log: `build/n2_ref_probe/red_hbd_chroma_rerank_build.log`.
- GREEN:
  - Focused HBD re-rank tests: 6 cases / 76 assertions; full l19 suite 42/42
    cases, 186,254 assertions (`build/n2_ref_probe/l19_after_hbd_chroma_rerank.log`).
  - `probe_hbd_chroma_rerank.py` (pre-re-rank CLI vs new CLI): 8 cases (10/12-bit
    4:4:4/4:2:2, 64x64 and 128x128 full chain, signal-bearing patterns); all
    old and new streams decode to their own encoder recon; 4 streams differ
    (`ldp_444_10b_tinymove_128_4f_full`, `ldp_444_12b_lowmove_128_4f_full`,
    `ldp_422_12b_lowmove_64_4f`, `ldp_422_12b_lowmove_128_4f_full`), proving
    the re-rank changed the decision. Log:
    `build/n2_ref_probe/probe_hbd_chroma_rerank.log`.
  - `probe_ldp_hbd_chroma.py` ALL_OK and `probe_12bit_ldp.py` ALL_OK;
    `probe_ldp_chroma_search.py` (pre-re-rank 47b5ceb CLI vs new CLI) all
    cases decode to their own recon (the 12 ramp/checker cases keep the same
    winner).
  - Full Release CTest 25/25 in 268.95 s; full Debug ASan CTest 25/25 in
    1091.71 s; GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_hbd_chroma_rerank_build.log`,
  `build/n2_ref_probe/l19_after_hbd_chroma_rerank.log`,
  `build/n2_ref_probe/probe_hbd_chroma_rerank.log`,
  `build/n2_ref_probe/probe_hbd_chroma_rerank_final.log`.

## 8-bit 4:4:4/4:2:2 low-delay P re-rank on the real planes (steering item 3, slice 3) (2026-12-31)

For 8-bit 4:4:4/4:2:2 low-delay P the searched leaf used the proxy decision's
mode/MV. This slice adds the real-plane 8-bit candidate re-rank after the
4:2:0-proxy decision:

- `src/l6_pipeline/inter_decision.h`: `InterRerankInput` (real 8-bit src/ref
  planes and strides, `fullLambda`, `chroma444`/`chroma422`, `qindex`,
  `allowHighPrecisionMv`, `interPredictionFn`), `InterRerankResult`
  (`chosenIndex`, `chosenCost`, `candCost`, `candSse`, `candRate`, `evaluated`)
  and `chooseInterCandidate`.
- `src/l6_pipeline/inter_decision.cpp`: `evaluateCandidate8` predicts through
  the l19 adapter with the real subsampling (4:4:4 0/0, 4:2:2 1/0, 4:2:0 1/1)
  into block-local byte planes (strides 64 / cw) and measures prediction SSE
  over luma plus every real chroma sample. `evaluateLossy8` scores the
  fixed-emission 8-bit chain: luma TX_64X64 DCT_DCT compacted to the 32x32
  token domain with `quantizeFp64x64Token`; chroma per TX_32X32 DCT_DCT TU
  (four per 64x64 4:4:4 plane, two per 32x64 4:2:2 plane) with
  `fwdTxfm2d32x32`, `quantizeFp32x32`, inverse transform on the prediction for
  the reconstruction SSE, and `txbEstimateCoeffBits` for the coefficient bits.
  Cost is RDCOST(`fullLambda`, rate, dist); lossless uses the real-plane
  prediction SSE and the trace candidate's `totalRate`, lossy uses
  `fastLumaRate + coeffBits`. Candidate buffers live in heap scratch
  (`RerankScratch8`).
- `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit 4:4:4/4:2:2 branch
  calls `chooseInterCandidate` on the real `srcYT/UT/VT` and padded
  `refYT/UT/VT` planes after `decideInterBlock64`; the winning
  mode/MV/ref/predmv/DRL replace the proxy winner on the emitted `ClBlk`, and
  `tileDecisions` stores it so restoration pass-2 emits the same leaf.
- Tests (`src/l19_encoder/tests/test_forced_inter_driver.cpp`): "8-bit
  re-rank: 4:4:4/4:2:2 candidates are scored on all real chroma samples" (two
  candidates, shifted real chroma; oracle prediction SSE = `candSse[0]`,
  `candSse[1] == 0`) and "8-bit re-rank: 4:4:4/4:2:2 lossy chroma
  reconstruction uses every TX_32X32 chroma TU" (per-TU textured-residual
  reconstruction oracle for 4:4:4 and 4:2:2).

NAMED DEVIATION (remaining for item 3): the candidate set still comes from the
4:2:0-proxy decision (ME/injection/full-RD front-end), and the lossless
qindex == 0 re-rank keeps the trace candidate's `totalRate` (the proxy chroma
rate) while distortion is measured on the real planes. Full-resolution
decision geometry remains open.

- RED: two new tests failed to compile on the pre-implementation header:
  `test_forced_inter_driver.cpp(1576,19): error C2039: 'InterRerankInput': is
  not a member of 'pipeline'` (plus undeclared `in`/`chooseInterCandidate`).
  Log: `build/n2_ref_probe/red_8bit_chroma_rerank_build.log`.
- GREEN:
  - Focused 8-bit re-rank tests: 2 cases / 28 assertions; full l19 suite 44/44
    cases, 186,282 assertions (`build/n2_ref_probe/l19_after_8bit_rerank.log`).
  - `probe_8bit_chroma_rerank.py` (pre-re-rank 6a6fd23 CLI vs new CLI): 10
    cases (8-bit 4:4:4/4:2:2, 64x64, 128x128 and 192x128 full chain, low-move /
    tiny-move / chroma-only patterns); all old and new streams decode to their
    own encoder recon; 6 streams differ (all low-move cases: 64x64 4:4:4 and
    4:2:2, 128x128 4:4:4 and 4:2:2 full chain, 192x128 4:4:4 and 4:2:2 full
    chain), proving the re-rank changed the decision. Log:
    `build/n2_ref_probe/probe_8bit_chroma_rerank.log`.
  - `probe_hbd_chroma_rerank.py` (6a6fd23 CLI vs new CLI): 8 HBD cases, 0
    stream differences - the 8-bit change leaves HBD decisions unchanged;
    `probe_ldp_hbd_chroma.py` ALL_OK and `probe_12bit_ldp.py` ALL_OK.
  - Full Release CTest 25/25 in 269.70 s; full Debug ASan CTest 25/25 in
    1090.10 s; GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_8bit_chroma_rerank_build.log`,
  `build/n2_ref_probe/l19_after_8bit_rerank.log`,
  `build/n2_ref_probe/probe_8bit_chroma_rerank.log`.

### Bounded size-matrix proof, part 3: searched low-delay P surface (2026-12-31)

The same committed instrument (`tools/probe_size_matrix.py`, extended with
`--pattern`) was re-run on the current HEAD, which carries the searched
4:4:4/4:2:2 low-delay P leaf and the real-plane 8-bit / HBD candidate re-rank
(2026-12-31 slices). All cases below passed (0 failures; decoded raw == encoder
recon from FFmpeg/libdav1d and libaom-av1, lossless recon == source, lossy
recon != source, matching byte length):

| Matrix | Formats | Shapes / frames / flags | Cases | Time |
|---|---|---|---|---|
| Low-delay P searched surface, lossless + q100 full chain, gop 4 | all 12 | 20 64-multiple shapes (64x64, 128x64, 64x128, 128x128, 192x64, 64x192, 192x128, 128x192, 192x192, 256x128, 128x256, 256x192, 192x256, 256x256, 320x192, 192x320, 320x256, 384x256, 256x384, 384x384), 4 frames | 480 | 259.0 s |
| Low-delay P mid-qp full chain, gop 4, `--qp 50` | all 12 | 64x64, 128x128, 192x128, 256x256, 4 frames (48 lossy qp50 + 48 repeated lossless) | 96 | 37.8 s |
| Low-delay P high-qp full chain, gop 4, `--qp 180` | all 12 | same 4 shapes, 4 frames (48 lossy qp180 + 48 repeated lossless) | 96 | 37.4 s |
| Low-delay P, 8 frames gop 4, lossless + q100 full chain | all 12 | 64x64, 128x128, 192x128, 256x256 | 96 | 60.6 s |
| Low-delay P, 8 frames gop 3, lossless + q100 full chain | all 12 | 64x64, 128x128 | 48 | 16.1 s |
| Low-delay P, 4 frames gop 8, lossless + q100 full chain | all 12 | 128x128, 192x128 | 48 | 15.9 s |
| Low-delay P multi-tile, 4 frames gop 4, lossless + q100 full chain, `--tiles 2x2` | all 12 | 128x128 | 24 | 7.6 s |
| Low-delay P multi-tile, `--tiles 3x2` | all 12 | 192x128 | 24 | 8.4 s |
| Low-delay P multi-tile, `--tiles 4x4` | all 12 | 256x256 | 24 | 17.0 s |
| Low-delay P checker-pattern full chain, gop 4, lossless + q100 (`--pattern checker`) | all 12 | 64x64, 128x128, 192x128, 256x256, 4 frames | 96 | 38.9 s |
| Low-delay P noise-pattern full chain, gop 4, lossless + q100 (`--pattern noise`) | all 12 | same 4 shapes, 4 frames | 96 | 43.5 s |
| **Part 3 total** | | | **1,128** | **543.1 s** |

Cumulative bounded matrix (part 1 + part 2 + part 3): **14,808 cases, 0 failures**.

Notes and updated coverage boundaries:

- This is the first matrix run on the searched low-delay P code: every
  format/depth combination (4:2:0, monochrome, 4:4:4, 4:2:2 at 8, 10 and 12
  bits) and every shape is decoded by both FFmpeg/libdav1d and libaom-av1 to
  the exact encoder recon, lossless recon equals the source, lossy recon
  differs from the source.
- Content patterns: `ramp` (default, unchanged pattern), `checker` (moving
  flat-tile checkerboard plus a linear ramp) and `noise` (deterministic
  multiply-xor hash texture). The new `--pattern` option is the only change to
  the committed instrument; the default `ramp` path produces the same bytes as
  before the option existed (`size3_ramp_sanity.log`).
- qp coverage for low-delay P is now qp 50, qp 100 and qp 180 plus lossless;
  multi-tile P coverage is 2x2 (128x128), 3x2 (192x128) and 4x4 (256x256) over
  all 12 formats; gop coverage is 3, 4 and 8.
- Still open: exhaustive shape coverage for 264..4096 (P now samples up to
  384x384; keyframes still sampled by the part-1 thin/4096-extent and
  large-shape matrices), 4096x4096, single-filter matrices beyond 4 shapes,
  frame counts beyond 8, and every content pattern for the keyframe matrices.
- Evidence logs: `build/n2_ref_probe/size3_p_shapes.log`,
  `build/n2_ref_probe/size3_p_q50.log`, `build/n2_ref_probe/size3_p_q180.log`,
  `build/n2_ref_probe/size3_p8f_gop4.log`, `build/n2_ref_probe/size3_p8f_gop3.log`,
  `build/n2_ref_probe/size3_p4f_gop8.log`, `build/n2_ref_probe/size3_p_tiles2x2.log`,
  `build/n2_ref_probe/size3_p_tiles3x2.log`, `build/n2_ref_probe/size3_p_tiles4x4.log`,
  `build/n2_ref_probe/size3_p_checker.log`, `build/n2_ref_probe/size3_p_noise.log`,
  `build/n2_ref_probe/size3_ramp_sanity.log`.

## Lossless 4:4:4/4:2:2 low-delay P re-rank on real-plane WHT coefficient bits (steering item 3, slice 4) (2026-12-31)

For lossless qindex == 0 the 4:4:4/4:2:2 re-rank had been scoring candidates by
real-plane prediction SSE with the trace candidate's totalRate (the
proxy full-RD rate). This slice replaces that with the real-plane lossless
rate model:

- `src/l6_pipeline/inter_decision.cpp`: `losslessTuBits` forms the lossless
  inter TU levels (fwht4x4, reference transpose, /4 - identical to the
  `losslessTx4x4` levels `emitLosslessInter4x4TU` / `emitHbdLosslessInter4x4TU`
  code), derives the eob from `defaultScan4x4`, and estimates the coefficient
  bits with `txbEstimateCoeffBits` over `buildDefaultInterRateTables(qindex 0,
  allowHighPrecisionMv 1)` at TX_4X4. `estimateLosslessBits8` /
  `estimateLosslessBitsHbd` walk every 4x4 TU of the real luma and both real
  chroma planes (4:4:4 64x64, 4:2:2 32x64, HBD 10/12-bit uint16 residual; luma
  only for monochrome). `chooseInterCandidate` and `chooseInterHbdCandidate`
  build the rate tables for qindex == 0 too, score lossless candidates with
  SSE 0 (exact recon) and rate = fastLumaRate + WHT coefficient bits, and cost
  RDCOST(fullLambda, rate, 0). The trace candidate's totalRate is no longer
  read by the re-rank.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: `LosslessBitOracle`
  (heap-allocated: InterRateTables is large) computes the same per-TU WHT
  bits over the real planes; three new tests:
  "8-bit re-rank: lossless 4:4:4/4:2:2 candidates are scored by real-plane
  WHT bits" (both candidates candSse == 0; candRate == fastLumaRate + oracle
  bits; RDCOST formula), "8-bit lossless re-rank: flat residual beats an
  equal-SSE dense residual" (two candidates with equal prediction SSE, 1024
  per TU: dense WHT levels vs DC-only; rate scoring picks candidate 1 where
  SSE scoring would tie at candidate 0) and "HBD re-rank: lossless
  4:4:4/4:2:2 candidates are scored by real-plane WHT bits" (10/12-bit, 4:4:4
  and 4:2:2). The three older HBD lossless re-rank tests were updated to the
  new contract (distortion 0, rate decides).

NAMED DEVIATION (remaining for item 3): the candidate set still comes from the
4:2:0-proxy decision; the re-rank no longer uses the trace totalRate.

- RED: the new lossless WHT oracle tests failed on the pre-implementation
  scoring: `CHECK( rr.candHbdSse[0] == 0u )` values 387072 == 0 and
  `CHECK( rr.candHbdRate[0] == tr.cands[0].fastLumaRate + bits0 )` values
  2000 == 7339880 (HBD 10-bit 4:2:2); 3 test cases, 26 failed assertions.
  Log: `build/n2_ref_probe/red_lossless_rate_test.log`.
- GREEN:
  - Focused lossless tests: 3 cases / 68 assertions; full l19 suite 46/46
    cases, 186,338 assertions (`build/n2_ref_probe/l19_after_lossless_rate.log`).
  - `probe_lossless_rerank.py` (old = CLI from d84eb50, new = current CLI): 24
    lossless cases (8/10/12-bit 4:4:4 and 4:2:2, low_move / tiny_move /
    chroma_only at 64x64 and low_move at 128x128 full chain); all old and new
    streams satisfy source == encoder recon == decoded raw; 1 stream differs
    (`ll_C422p12_tiny_move_64_4f`, recon unchanged), proving the real-plane
    WHT rate changed a lossless decision. Log:
    `build/n2_ref_probe/probe_lossless_rerank.log`.
  - Re-run on the new CLI: `probe_8bit_chroma_rerank.py` 10 cases ALL_OK (6
    stream differences), `probe_hbd_chroma_rerank.py` 8 HBD cases unchanged
    (ALL_OK), `probe_ldp_hbd_chroma.py` ALL_OK, `probe_12bit_ldp.py` ALL_OK.
  - Full Release CTest 25/25 in 259.86 s; full Debug ASan CTest 25/25 in
    1079.64 s; GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_lossless_rate_test.log`,
  `build/n2_ref_probe/l19_after_lossless_rate.log`,
  `build/n2_ref_probe/probe_lossless_rerank.log`,
  `build/n2_ref_probe/probes_after_lossless_rate.log`.


## Bounded size-matrix proof, part 4: exhaustive low-delay P shapes, single P filters, qp extremes, 16-frame P; 8-bit low-delay P CDEF fidelity fix (2026-12-31)

Part 4 of the bounded decoder-verified size matrix ran on the searched low-delay
P code. Every case requires decoded raw == encoder recon from FFmpeg/libdav1d
and libaom-av1, lossless recon == source, lossy recon != source and matching
byte length:

| Matrix | Formats | Shapes / frames / flags | Cases | Time |
|---|---|---|---|---|
| Low-delay P exhaustive 64-multiple shapes 64..384 (36 shapes, 6x6 grid), lossless + q100 full chain, gop 4 | all 12 | 36 shapes, 4 frames | 864 | 553.1 s |
| Low-delay P single filter `--filter-set deblock`, gop 4 | all 12 | 64x64, 128x128, 192x128, 256x256, 4 frames | 96 | 30.5 s |
| Low-delay P single filter `--filter-set cdef`, gop 4 | all 12 | same 4 shapes, 4 frames | 96 | 31.0 s |
| Low-delay P single filter `--filter-set restoration`, gop 4 | all 12 | same 4 shapes, 4 frames | 96 | 39.5 s |
| Low-delay P `--qp 20` full chain, gop 4 | all 12 | same 4 shapes, 4 frames (48 lossy qp20 + 48 repeated lossless) | 96 | 39.9 s |
| Low-delay P `--qp 220` full chain, gop 4 | all 12 | same 4 shapes, 4 frames (48 lossy qp220 + 48 repeated lossless) | 96 | 39.6 s |
| Low-delay P 16 frames gop 4, lossless + q100 full chain | all 12 | 64x64, 128x128 | 48 | 26.9 s |
| **Part 4 total** | | | **1,392** | **760.5 s** |

Cumulative bounded matrix (part 1 + part 2 + part 3 + part 4): **16,200 cases,
0 failures**. The part-3 matrices (936 cases inside the existing baseline) were
re-run after the CDEF fix and also passed with 0 failures
(`build/n2_ref_probe/size3_all_fix.log`).

### The bug the `--qp 220` matrix found

The first part-4 run failed 5 of the 96 `--qp 220` cases: `420_8_192x128`,
`420_8_256x256`, `mono_8_128x128`, `mono_8_192x128` and `mono_8_256x256`
(`size4_p_q220_before_fix.log`; encoder, decoder and libaom all exit 0, decoded
raw == encoder recon false, both decoders agreed with each other). Isolation
(`q220_diag.log`, `q220_sweep.log`, `q220_locate2.log`):

- Only 8-bit low-delay P with `--cdef` diverged; `--deblock` alone,
  `--restoration` alone and no filters matched. 10-bit (HBD) matched at qp220.
- 420_8 192x128 qp220 `--cdef`: 21,551 diff bytes in frames 1-3 (Y/U/V);
  mono_8 128x128 qp220 `--cdef`: 31,705 in frames 1-3 (Y); 10-bit 192x128
  qp220 `--cdef`: 0.
- qindex sweep: 420_8 192x128 `--cdef` matched at qp 20/100/150/180/190/191/
  192/193/200 and diverged at qp 220 (21,551) and qp 255 (81,088); mono_8
  128x128 matched through qp 192 and diverged at qp 193 (2,912), qp 220
  (31,705) and qp 255; single-frame keyframes matched at qp 180/192/220/255.
- The diverging region was always whole 64x64 blocks (about 3,000 of 4,096
  luma pixels per block), e.g. 420_8 128x128 qp220 frame 2 fb(0,0) Y 3,144 /
  U 638 / V 649; mono_8 qp193 frame 3 fb(0,0) Y 2,912.

A temporary env-gated dump of the pre-CDEF and post-CDEF recon
(`q220_dbg_prepost.log`) pinned the cause: in 420_8 128x128 qp220 frame 2
fb(0,0), decoder output == pre-CDEF recon exactly (0 differing bytes) while
post-CDEF recon differed from the decoder in those 3,144 bytes. The decoder
had not filtered that 64x64 block at all.

Root cause: AV1 CDEF omits 8x8 units whose four mi cells are all `skip`
(`computeCdefList` / `svt_sb_compute_cdef_list`). At high qindex a low-delay P
tile can be coded as a whole-block skip (the tile data carries `skip=1`), so
decoders leave it untouched; the encoder glue built its CDEF mi-grid with
`skip = false` everywhere and filtered the skipped block anyway. A second
fidelity gap in the same glue: the P-frame strength pick was hardcoded to the
keyframe/intra branch of `svt_pick_cdef_from_qp` (enc_cdef.c:835); the
reference uses the inter formulas for a P frame.

Fix:

- `src/l6_pipeline/cdef_apply.h/.cpp`: `applyCdefToRecon8` gains trailing
  `bool isKeyFrame = true` and `const std::uint8_t* blockSkip = nullptr`;
  `applyCdefToRecon10` gains trailing `bool isKeyFrame = true`. The strength
  pick sets `pq.isKeyFrame = isKeyFrame; pq.intraOnly = isKeyFrame`, so
  keyframe callers keep the intra formulas and low-delay P passes `false` for
  the reference inter formulas. When `blockSkip` is non-null, a set flag
  marks the 16x16 mi cells of that 64x64 block as skip so `computeCdefList`
  drops its units exactly as the decoder does (and neighbouring blocks do not
  treat the skipped block as a filtered halo).
- `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit multi-tile low-delay P
  path builds `cdefBlockSkip` from the emitted tile decisions
  (`tileDecisions[t].block_mi.skip`) and passes `keyframe` plus that grid to
  `applyCdefToRecon8`; the 10-bit path passes `keyframe` to
  `applyCdefToRecon10` (the HBD leaf emits every 64x64 block with skip=0, so
  the all-not-skip grid is correct there).
- `src/l6_pipeline/tests/test_p5_cdef_apply.cpp`: three new tests:
  "P5 CDEF-1d: applyCdefToRecon8 excludes skipped 64x64 blocks from the CDEF
  list" (top-left 64x64 flagged skip stays byte-identical in Y and its 32x32
  chroma block stays byte-identical; the kept block is filtered), and the two
  "P5 CDEF-1e" tests: `applyCdefToRecon8` at q100 returns the inter pack
  (y, uv) = (4, 0) for a P frame versus the keyframe (4, 4), and
  `applyCdefToRecon10` at q220 returns inter (17, 13) for a P frame versus
  keyframe (43, 7).

- RED: the new tests failed to compile on the pre-implementation signature:
  `test_p5_cdef_apply.cpp(120,5): error C2660:
  'pipeline::applyCdefToRecon8': function does not take 14 arguments` and
  `test_p5_cdef_apply.cpp(153,5): error C2660: ... does not take 13 arguments`
  (`build/n2_ref_probe/red_cdef_skip_build.log`). The behavioral RED is the
  pre-fix matrix failure above.
- GREEN:
  - Focused l6 CDEF-apply tests: 6 cases / 39 assertions
    (`green_cdef_skip_l6.log`); full l6 suite 576/576 cases, 1,499,070
    assertions (`l6_after_cdef_fix.log`); full l19 46/46 cases, 186,338
    assertions (`l19_after_cdef_fix.log`); full CLI 74/74 cases, 951,267
    assertions (`cli_after_cdef_fix.log`).
  - `size4_p_q220` rerun: 96 cases, 0 failures (`size4_q220_fix.log`);
    `q220_sweep_after_fix.py`: 30 cases, 0 failures (`q220_sweep_after_fix.log`)
    - 420_8 192x128 `--cdef` at qp 20/100/150/180/192/193/200/220/255, mono_8
    128x128 `--cdef` at qp 180/191/192/193/220/255, single-frame keyframes at
    qp 180/192/220 (420_8) and 220/255 (mono_8), 8-bit 4:4:4/4:2:2 64x64
    `--cdef` and 128x128 full chain at qp 220, and 10-bit 4:4:4/4:2:2 64x64
    `--cdef` and 128x128 full chain at qp 220, all enc=0 dec=0 diff=0.
  - Part-4 full rerun: 1,392 cases, 0 failures (`size4_all_fix.log`); part-3
    rerun: 936 cases, 0 failures (`size3_all_fix.log`).
  - `probes_after_cdef_fix.log`: `probe_8bit_chroma_rerank.py` 10 cases ALL_OK
    (10 stream differences vs the pre-fix CLI, up from 6: the P-frame inter
    strength pick changes the CDEF strengths in the filtered cases);
    `probe_hbd_chroma_rerank.py` 8 cases ALL_OK (3 stream differences vs the
    pre-fix CLI, up from 0, same reason); `probe_ldp_hbd_chroma.py` ALL_OK;
    `probe_12bit_ldp.py` ALL_OK; `probe_lossless_rerank.py` 24 cases ALL_OK
    (1 stream difference, unchanged).
  - Full Release CTest 25/25 in 280.17 s (`ctest_release_cdef_fix.log`); full
    Debug ASan CTest 25/25 in 1091.18 s (`ctest_asan_cdef_fix.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_cdef_fix.log`).
- Evidence files: `build/n2_ref_probe/red_cdef_skip_build.log`,
  `build/n2_ref_probe/size4_p_q220_before_fix.log`,
  `build/n2_ref_probe/q220_diag.log`, `build/n2_ref_probe/q220_sweep.log`,
  `build/n2_ref_probe/q220_locate2.log`,
  `build/n2_ref_probe/q220_dbg_prepost.log`,
  `build/n2_ref_probe/q220_sweep_after_fix.log`,
  `build/n2_ref_probe/size4_q220_fix.log`, `build/n2_ref_probe/size4_all_fix.log`,
  `build/n2_ref_probe/size3_all_fix.log`.

Updated coverage boundaries: low-delay P shapes are now exhaustive for every
64-multiple shape 64..384 (36 shapes); single-filter P matrices cover 4 shapes
and all 12 formats; qp coverage is now qp 20/50/100/180/220 in the matrix (qp
255 covered by the sweep on 420_8 192x128 and mono_8 128x128); frame counts go
up to 16 for low-delay P. Still open: exhaustive shape coverage beyond 384 for
P and beyond the part-1/2 keyframe bounds, 4096x4096, every content pattern for
the keyframe matrices, and the HBD full-RD decision/proxy-candidate-set gaps
listed above.


## HBD low-delay P decision, slice 1: HBD skip decision, skip-aware HBD inter leaf, 10-bit skip grids (2026-12-31)

Steering item 1 (full HBD decision path for low-delay P 4:2:0/mono) had left
the HBD leaf inconsistent with the decision state: `encodeHbd10InterLeaf`
overwrote `skip`/`tx_depth` to 0, so every 64x64 leaf always coded a TX_64X64
residual and `F1FrameDecision.skip/txDepth` reported the proxy's state rather
than what was signalled, and there was no skip decision on the HBD planes.
This slice adds the HBD skip decision and makes the leaf, deblock and CDEF
consume it.

- `src/l6_pipeline/inter_decision.h/.cpp`: `InterHbdRerankInput` gains
  `int skipSearch`; `InterHbdRerankResult` gains
  `std::uint8_t candHbdSkip[kInterDecisionMaxCands]`. In
  `chooseInterHbdCandidate` (lossy qindex > 0, skipSearch set) each candidate
  evaluates both options on the HBD planes: the coded residual
  (`RDCOST(fullLambdaHbd, fastLumaRate + coeffBits, reconSse)`) and skip
  (`RDCOST(fullLambdaHbd, fastLumaRate, predSse)`, reconstruction =
  prediction, no coefficient bits). Skip wins when its RDCOST is <= the
  residual RDCOST (ties prefer skip); `candHbdSse/candHbdRate/candCost` are
  the chosen option's values and `candHbdSkip` records the choice. Without
  `skipSearch` the previous residual-only contract is unchanged.
- `src/l19_encoder/forced_inter_driver.cpp`: the HBD 4:2:0/mono low-delay P
  branch normalizes the proxy `skip`/`tx_depth` to 0 after
  `decideInterBlock64`, sets `hrIn.skipSearch = 1`, and on a re-rank winner
  copies `hr.candHbdSkip[hbdChosen]` to `blk.block_mi.skip` (and to
  `tileDecisions` and `F1FrameDecision.skip`). The 10-bit deblock mi-grid and
  the new 10-bit CDEF `blockSkip` grid now read
  `tileDecisions[t].block_mi.skip` instead of the hardcoded all-not-skip
  state. The HBD 4:4:4/4:2:2 leaf still keeps skip=0
  (`encodeFrameInterZeroMvChromaHbd10Q` writes skip=0), and its branch already
  normalizes the proxy state.
- `src/l6_pipeline/pipeline.cpp`: `encodeHbd10InterLeaf` honors
  `searchedDecision->block_mi.skip` for lossy qindex > 0: it writes the skip
  flag through `writeSearchedInterLeafSymbols`, writes the TX_MODE_SELECT
  tx-size symbol with the skip context, and when skip=1 skips the luminance
  and chroma TX/quant/coefficient/recon blocks (recon stays the prediction).
  Lossless qindex == 0 still codes the 4x4 WHT residual chain with skip=0;
  tx_depth remains 0 (TX_64X64 luma, TX_32X32 chroma when not skipped).
- `src/l6_pipeline/cdef_apply.h/.cpp`: `applyCdefToRecon10` gains trailing
  `const std::uint8_t* blockSkip = nullptr`; the 16x16 mi-cell skip marking is
  factored into `markSkippedBlocks` and used by both the 8-bit and 10-bit
  apply.
- Tests: l19 `HBD re-rank: skip option wins when the HBD residual cost exceeds
  the prediction distortion` (10/12-bit high-frequency residual at qindex 220:
  skipSearch off keeps skip 0 and residual rate >= fastLumaRate; skipSearch on
  selects skip=1, candHbdSse == prediction SSE, candHbdRate == fastLumaRate,
  RDCOST formula and cost <= residual cost); l6 `P5 CDEF-1d:
  applyCdefToRecon10 excludes skipped 64x64 blocks from the CDEF list`.

- RED: l6 `test_p5_cdef_apply.cpp(182,5): error C2660:
  'pipeline::applyCdefToRecon10': function does not take 15 arguments`; l19
  `test_forced_inter_driver.cpp(1364,9): error C2039: 'candHbdSkip': is not a
  member of 'pipeline::InterHbdRerankResult'`, `(1368,12): error C2039:
  'skipSearch': is not a member of 'pipeline::InterHbdRerankInput'`,
  `(1372,9): error C2039: 'candHbdSkip' ...`
  (`red_hbd_skip_l6_build.log`, `red_hbd_skip_l19_build.log`).
- GREEN:
  - Focused l6 CDEF tests 7 cases/43 assertions (`green_hbd_skip_l6.log`);
    focused l19 skip test 1 case/20 assertions (`green_hbd_skip_l19.log`);
    full l6 577/577 cases, 1,499,074 assertions (`l6_after_hbd_skip.log`);
    full l19 47/47 cases, 186,358 assertions (`l19_after_hbd_skip.log`);
    CLI 74/74 cases, 951,267 assertions (`cli_after_hbd_skip.log`).
  - `probe_hbd_skip.py` (old = CLI from 345f9c3, new = current): 32 cases -
    10/12-bit 4:2:0/mono at 128x128 and 192x128, qp 100/180/220/255 full chain,
    lossless full chain, `--cdef` and `--deblock` at qp 220, plus 8-bit
    4:2:0 and 10-bit 4:4:4/4:2:2 controls; every old and new stream decoded by
    FFmpeg/libdav1d and libaom-av1 to its own encoder recon, lossless recon ==
    source. 25 HBD streams changed: 420_10 128x128 full chain 10,043 -> 4,033
    bytes at q100, 2,890 -> 1,262 at q180, 1,124 -> 693 at q220, 630 -> 438 at
    q255; mono_10 128x128 4,176 -> 1,646 at q100, 571 -> 461 at q220; 420_10
    192x128 1,394 -> 921 at q220; `--deblock` q220 1,083 -> 604; `--cdef`
    q220 1,071 -> 603. 12-bit deltas are small (420_12 q100 333 -> 342, q180
    287 -> 289, q220 267 -> 263, q255 252 -> 235; mono_12 q100 217 -> 224,
    q180 199 -> 199, q220 187 -> 184, q255 192 -> 176). Lossless, the 8-bit
    4:2:0 control and the 10-bit 4:4:4/4:2:2 controls are byte-identical
    (`probe_hbd_skip.log`).
  - Re-run on the new CLI: `probe_hbd_chroma_rerank.py` 8 cases ALL_OK (3
    stream differences), `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`,
    `probe_12bit_420_ldp.py`, `probe_mono12.py`, `probe_hbd_ldp_filters.py`
    ALL_OK, `probe_hbd_rerank_diff.py` 12 cases ALL_OK (10 differences),
    `probe_lossless_rerank.py` 24 cases ALL_OK (1 difference),
    `probe_8bit_chroma_rerank.py` 10 cases ALL_OK (10 differences)
    (`probes_after_hbd_skip.log`).
  - Proof-matrix part 3 (936 cases, 483.6 s) and part 4 (1,392 cases, 722.0 s)
    re-run on the new code with isolated `--out` directories: both 0 failures
    (`size3_all_hbd_skip2.log`, `size4_all_hbd_skip2.log`). The first
    concurrent attempt shared the default output directory and reported one
    bogus `420_8_64x64_ll_full` failure with an empty decoded file (both
    decoders agreed, lossless recon mismatch); the case passes in isolation
    (`size_matrix_check`), confirming a harness filename collision rather than
    an encoder defect.
  - Full Release CTest 25/25 in 271.57 s (`ctest_release_hbd_skip.log`); full
    Debug ASan CTest 25/25 in 1095.11 s (`ctest_asan_hbd_skip.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_hbd_skip.log`).
- Evidence files: `build/n2_ref_probe/red_hbd_skip_l6_build.log`,
  `build/n2_ref_probe/red_hbd_skip_l19_build.log`,
  `build/n2_ref_probe/green_hbd_skip_l6.log`,
  `build/n2_ref_probe/green_hbd_skip_l19.log`,
  `build/n2_ref_probe/probe_hbd_skip.log`,
  `build/n2_ref_probe/probes_after_hbd_skip.log`,
  `build/n2_ref_probe/size3_all_hbd_skip2.log`,
  `build/n2_ref_probe/size4_all_hbd_skip2.log`.

NAMED DEVIATION remaining for the HBD low-delay P decision: the skip flag is
decided on the HBD planes by this slice, but TX_64X64 luma / TX_32X32 chroma
remain fixed in the emitted HBD leaf (no TX-depth / reduced-TX search), and
the candidate set/ME/injection plus the trace-producing full-RD stage remain
8-bit. The full reference-shaped HBD full-RD decision therefore remains open.


## HBD low-delay P decision, slice 2: HBD TX-depth decision and depth-1 HBD leaf emission (2026-12-31)

After slice 1 (skip), the non-skipped HBD 4:2:0/mono leaf still always coded
one TX_64X64 luma TU. At this cell the reference full-RD TX search covers
depth 0 (TX_64X64) and depth 1 (four TX_32X32 luma TUs): `get_end_tx_depth`
returns 2 for BLOCK_64X64 and ENC_MR TXS level 2 caps the inter square class at
`interClassMaxDepthSq = 1` (txShortcutLevel 0, so no bypass). This slice adds
that HBD depth decision and emission.

- `src/l6_pipeline/inter_decision.h/.cpp`: `InterHbdRerankInput` gains
  `int txSearch`; `InterHbdRerankResult` gains
  `std::uint8_t candHbdTxDepth[kInterDecisionMaxCands]`. `evaluateHbdLossy`
  takes `txDepth`: depth 0 keeps the existing TX_64X64 chain (log_scale 2); depth
  1 transforms, quantizes (log_scale 1), inverse-reconstructs and
  coefficient-bit-estimates four TX_32X32 luma TUs, accumulating recon SSE and
  coefficient bits. `chooseInterHbdCandidate` (lossy, `txSearch`) evaluates
  both depths for each candidate, applies the skip option per depth, and picks
  the lowest RDCOST (strict <, depth 0 first); `candHbdTxDepth` records the
  chosen depth (0 when skip wins).
- `src/l6_pipeline/pipeline.cpp`: `encodeHbd10InterLeaf` honors
  `searchedDecision->block_mi.tx_depth` for non-skipped lossy blocks: writes
  `writeSearchedInterLeafTxSize(w, BLOCK_64X64, txDepth, skip, 16, 16)`, and at
  depth 1 codes four TX_32X32 luma TUs in `txOrg[64x64][inter]` order through
  `highbdFwdTxfmHb` / `quantizeFpHb` (log_scale 1) / `invTxfm2dAddHb32x32`,
  each with `writeBlockCoeffs(..., BLOCK_64X64, eob, oy/4, ox/4, 1, DC_PRED,
  COMPONENT_LUMA, DCT_DCT, qindex, 1)`. Chroma remains two TX_32X32 TUs;
  lossless and the 4:4:4/4:2:2 HBD leaf keep depth 0.
- `src/l19_encoder/forced_inter_driver.cpp`: the HBD 4:2:0/mono branch sets
  `hrIn.txSearch = 1`; on a re-rank winner it copies
  `hr.candHbdTxDepth[hbdChosen]` to `blk.block_mi.tx_depth` (with `skip`),
  updates `tileDecisions` and `F1FrameDecision.txDepth`, and the 10-bit deblock
  mi-grid now reads `tileDecisions[t].block_mi.tx_depth` (deblock level
  selection depends on the block TX size for non-skip blocks).
- Tests: l19 `HBD re-rank: TX search picks depth 1 when four TX_32X32 TUs
  beat one TX_64X64` (10/12-bit checkerboard residual at qindex 10; txSearch
  off keeps depth 0; txSearch on selects depth 1 with lower candHbdSse and
  candCost and the RDCOST formula).

- RED: `test_forced_inter_driver.cpp(1445,9): error C2039: 'candHbdTxDepth':
  is not a member of 'pipeline::InterHbdRerankResult'`, `(1447,12): error
  C2039: 'txSearch': is not a member of 'pipeline::InterHbdRerankInput'`,
  `(1451,9): error C2039: 'candHbdTxDepth' ...`
  (`red_hbd_tx_build.log`).
- GREEN:
  - Focused TX-search test 1 case/16 assertions (`green_hbd_tx_l19.log`);
    full l19 48/48 cases, 186,374 assertions (`l19_after_hbd_tx.log`); full l6
    577/577 cases, 1,499,074 assertions (`l6_after_hbd_tx.log`); CLI 74/74
    cases, 951,267 assertions (`cli_after_hbd_tx.log`).
  - `probe_hbd_tx.py` (old = CLI from d9e7212, new = current): 36 cases -
    10/12-bit 4:2:0/mono checker at qp 40/100/180/220 full chain, noise at qp
    100 full chain, deblock-only at qp 100, 192x128 full chain at qp 100,
    lossless full chain, plus ramp, 8-bit 4:2:0 and 10-bit 4:4:4/4:2:2
    controls; all old/new streams decoded by FFmpeg/libdav1d and libaom-av1 to
    their own encoder recon, lossless recon == source. 14 streams changed on
    high-frequency content where depth 1 wins: 420_10 checker q40 2,398 ->
    5,968 bytes; 420_10 noise q100 20,121 -> 36,179; mono_10 checker q40 701 ->
    3,626; mono_10 noise q100 3,800 -> 19,777; 420_12 checker q40 1,521 ->
    2,424, q100 496 -> 671; 420_12 noise q100 20,342 -> 30,440; 420_12
    checker 192x128 q100 692 -> 972 and deblock-only 404 -> 608; mono_12
    checker q40 540 -> 1,292, q100 235 -> 361; mono_12 noise q100 3,446 ->
    13,550; mono_12 checker 192x128 q100 320 -> 515 and deblock-only 192 ->
    322. Unchanged (byte-identical): checker at qp 180/220 (quantized away),
    ramp q100 (4,033 B), all four lossless cases, the 8-bit 4:2:0 checker
    control and the 10-bit 4:4:4/4:2:2 checker controls (`probe_hbd_tx.log`).
  - Re-run on the new CLI: `probe_hbd_skip.py` 32 cases PROBE_OK,
    `probe_hbd_chroma_rerank.py` 8 ALL_OK (3 differences),
    `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`, `probe_12bit_420_ldp.py`,
    `probe_mono12.py`, `probe_hbd_ldp_filters.py` ALL_OK,
    `probe_hbd_rerank_diff.py` 12 ALL_OK (12 differences),
    `probe_lossless_rerank.py` 24 ALL_OK (1 difference),
    `probe_8bit_chroma_rerank.py` 10 ALL_OK (10 differences)
    (`probes_after_hbd_tx.log`).
  - Proof-matrix part 3 (936 cases, 496.2 s) and part 4 (1,392 cases, 734.6 s)
    re-run on the new code in isolated `--out` directories: both 0 failures
    (`size3_all_hbd_tx.log`, `size4_all_hbd_tx.log`).
  - Full Release CTest 25/25 in 277.71 s (`ctest_release_hbd_tx.log`); full
    Debug ASan CTest 25/25 in 1071.77 s (`ctest_asan_hbd_tx.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_hbd_tx.log`).
- Evidence files: `build/n2_ref_probe/red_hbd_tx_build.log`,
  `build/n2_ref_probe/green_hbd_tx_l19.log`,
  `build/n2_ref_probe/probe_hbd_tx.log`,
  `build/n2_ref_probe/probes_after_hbd_tx.log`,
  `build/n2_ref_probe/size3_all_hbd_tx.log`,
  `build/n2_ref_probe/size4_all_hbd_tx.log`.

NAMED DEVIATION remaining for the HBD low-delay P decision: skip and TX depth
0/1 are now decided on the HBD planes and emitted, but TX types stay DCT_DCT
(reduced TX set; the reference full-RD's multi-type TXT search is off in this
cell: txtLevel 0, so only DCT_DCT is admissible here), TX depth 2 is outside
the ENC_MR inter class cap, and the candidate set/ME/injection plus the
trace-producing 8-bit full-RD stage remain 8-bit. Full reference-shaped HBD
full-RD remains open.


## HBD low-delay P decision, slice 3: lossy re-rank rate aligned to reference svt_aom_full_cost (2026-12-31)

The HBD re-rank cost model was still ad hoc: it used fastLumaRate + coefficient
bits, ignored fastChromaRate, the TX-size symbol rate, the skip-factor symbol
bits and the reference's no-coefficient arm, and tied its skip test with <=.
The reference full loop sizes one 64x64 inter candidate with svt_aom_full_cost
(rd_cost.c:1349-1470): nonSkipTxSizeBits = getTxSizeBits(ctx, cand, txDepth,
blockHasCoeff) and skipFacBits[skipCoeffCtx][0/1] from the rate-estimation
context; the skip decision inside fullCost uses strict `<`.

- `src/l6_pipeline/inter_decision.h/.cpp`: `InterHbdRerankResult` gains
  `candHbdCoeffBits`; `evaluateHbdLossy` reports `blockHasCoeff` (any eob > 0
  across luma and chroma TUs). `hbdTxSizeBits` builds the reference
  `FullCostCtx` for the 64x64 decision cell (bsize BLOCK_64X64, bwidth/bheight
  64, blkOrg 0/0, up/left unavailable, above/left bsize 0, inter flags 0,
  mb_to_right/bottom_edge 0, zero TX-context arrays, TX_MODE_SELECT, skipCoeffCtx
  0, blkSkipDecision 1, shutFastRate 0) and calls `l16_rdo::getTxSizeBits`.
  In `chooseInterHbdCandidate` (lossy qindex > 0) for each admissible TX depth:
  - coded residual: rate = fastLumaRate + fastChromaRate + coeffBits +
    hbdTxSizeBits(depth, true) + skipFacBits[0][0];
  - no coefficient (blockHasCoeff false): rate = fastLumaRate +
    fastChromaRate + skipFacBits[0][1], skip = 1 (reconstruction = prediction);
  - with skipSearch on a coded residual: skip rate = fastLumaRate +
    fastChromaRate + skipFacBits[0][1] (inter skip has no TX-size symbol
    bits), chosen only when its RDCOST is strictly smaller.
  Lossless qindex == 0 keeps the slice-4 real-plane WHT coefficient-bit model
  (fastLumaRate + WHT bits).
- Tests (`src/l19_encoder/tests/test_forced_inter_driver.cpp`): rewrote the
  skip test as `HBD re-rank: zero-coefficient residual is coded as skip with
  the fullCost no-coeff rate` (10/12-bit qindex-220 checkerboard: candHbdSkip
  1, candHbdCoeffBits 0, candHbdSse == predSse, candHbdRate == fastLumaRate +
  fastChromaRate + skipFacBits[0][1], both skipSearch off and on); added
  `HBD re-rank: lossy rate follows the reference fullCost components` (10/12-bit
  qindex-10 checkerboard: oracle getTxSizeBits > 0 and skipFacBits[0][0] from
  fresh default inter rate tables; candHbdRate equals the fullCost sum;
  fastChromaRate + 37 raises the rate by 37; skipSearch on chooses skip=1 with
  rate fastLumaRate + fastChromaRate + skipFacBits[0][1] and cost below the
  residual cost).

- RED: `test_forced_inter_driver.cpp(1370,13), (1477,9), (1480,9): error
  C2039: 'candHbdCoeffBits': is not a member of
  'pipeline::InterHbdRerankResult'` (`red_hbd_cost_build.log`).
- GREEN:
  - Focused HBD cost tests 5 cases/124 assertions (`focused_hbd_cost.log`);
    full l19 49/49 cases, 186,410 assertions (`l19_after_hbd_cost.log`); full
    l6 577/577 cases, 1,499,074 assertions (`l6_after_hbd_cost.log`); CLI 74/74
    cases, 951,267 assertions (`cli_after_hbd_cost.log`).
  - `probe_hbd_cost.py` (old = CLI from dbddb12, new = current): 68 cases -
    10/12-bit 4:2:0/mono x ramp/checker/noise x qp 40/100/180/220 full chain,
    192x128 checker q100 full chain, checker cdef-only and deblock-only at qp
    100, lossless noise full chain, plus 8-bit ramp/checker and 10-bit
    4:4:4/4:2:2 checker controls; all old/new streams decoded by
    FFmpeg/libdav1d and libaom-av1 to their own encoder recon, lossless recon
    == source. 7 streams changed, all 12-bit: 420_12 ramp q100 342 -> 333
    bytes, q180 289 -> 290, q220 263 -> 262; mono_12 ramp q180 199 -> 199,
    q220 184 -> 185; mono_12 checker q40 1,292 -> 1,129, q220 134 -> 134. All
    10-bit streams, 8-bit controls, 4:4:4/4:2:2 controls and lossless are
    byte-identical (`probe_hbd_cost.log`).
  - Re-run on the new CLI: `probe_hbd_tx.py` 36 cases ALL_OK (14 differences),
    `probe_hbd_skip.py` 32 cases PROBE_OK, `probe_hbd_chroma_rerank.py` 8 ALL_OK
    (3 differences), `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`,
    `probe_12bit_420_ldp.py`, `probe_mono12.py`, `probe_hbd_ldp_filters.py`
    ALL_OK, `probe_hbd_rerank_diff.py` 12 ALL_OK (12 differences),
    `probe_lossless_rerank.py` 24 ALL_OK (1 difference),
    `probe_8bit_chroma_rerank.py` 10 ALL_OK (10 differences)
    (`probes_after_hbd_cost.log`).
  - Proof-matrix part 3 (936 cases, 490.4 s) and part 4 (1,392 cases, 730.5 s)
    re-run on the new code in isolated `--out` directories: both 0 failures
    (`size3_all_hbd_cost.log`, `size4_all_hbd_cost.log`).
  - Full Release CTest 25/25 in 264.25 s (`ctest_release_hbd_cost.log`); full
    Debug ASan CTest 25/25 in 1067.32 s (`ctest_asan_hbd_cost.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_hbd_cost.log`).
- Evidence files: `build/n2_ref_probe/red_hbd_cost_build.log`,
  `build/n2_ref_probe/focused_hbd_cost.log`,
  `build/n2_ref_probe/probe_hbd_cost.log`,
  `build/n2_ref_probe/probes_after_hbd_cost.log`,
  `build/n2_ref_probe/size3_all_hbd_cost.log`,
  `build/n2_ref_probe/size4_all_hbd_cost.log`.

NAMED DEVIATION remaining for the HBD low-delay P decision: the lossy rate now
matches fullCost for the emitted fixed chain (fastLuma/fastChroma, coefficient
bits, TX-size bits at the cell's zero TX context, skip-factor bits, strict-<
skip), but the candidate set/ME/injection and trace-producing full-RD stage
remain 8-bit and the emitted transport is the fixed HBD leaf (TX depths 0/1,
DCT_DCT only, chroma TX_32X32), not the full reference MDS1..MDS3 loop.


## HBD low-delay P 4:4:4/4:2:2 skip decision and skip-aware HBD zero-MV chroma leaf (steering item 1/3, slice 4) (2026-12-31)

After slices 1-3 the HBD 4:2:0/mono leaf decided skip and TX depth on the HBD
planes, but the HBD 4:4:4/4:2:2 low-delay P branch still forced skip=0: it
neither enabled skipSearch nor let its emitter signal skip, so every 64x64
block coded a TX_64X64 luma + TX_32X32 chroma residual even when the HBD
re-rank's fullCost no-coefficient arm (or a cheaper skip option) selected
skip=1.

- `src/l19_encoder/forced_inter_driver.cpp`: the HBD 4:4:4/4:2:2 branch sets
  `hrIn.skipSearch = 1`; on a re-rank winner it copies
  `hr.candHbdSkip[hbdChosen]` to `blk.block_mi.skip` and reports it in
  `F1FrameDecision.skip` (with `tx_depth` staying 0: the 4:4:4/4:2:2 leaf
  keeps TX_64X64 luma and four/two TX_32X32 chroma TUs).
- `src/l6_pipeline/pipeline.cpp`: `encodeFrameInterZeroMvChromaHbd10Q`
  computes `skip = qindex != 0 && searched && searchedDecision->block_mi.skip
  != 0`, passes the skip flag to `writeSearchedInterLeafSymbols` and the skip
  context to `writeSearchedInterLeafTxSize`, and runs the luma/chroma residual
  chains only in the `else if (!skip)` arm. Recon stays the searched
  prediction when skip=1. Lossless qindex == 0 and the 8-bit
  `encodeFrameInterZeroMvChromaQ` are unchanged.
- The 10-bit deblock mi-grid and the CDEF `blockSkip` grid already read
  `tileDecisions[t].block_mi.skip`, so they follow the newly signalled skip
  without further changes.
- Test (`src/l19_encoder/tests/test_forced_inter_driver.cpp`):
  `HBD 4:4:4/4:2:2 low-delay P: zero-residual P frame is coded as skip` -
  10/12-bit 4:4:4 and 4:2:2 at 64x64; frame 0 is a flat keyframe, frame 1 uses
  the frame-0 recon as source so every TU eobs to zero; asserts
  F1FrameDecision.skip == 1 and recon == source.

- RED: `test_forced_inter_driver.cpp(1625): ERROR: CHECK( d1.skip == 1u )`
  values `CHECK( 0 == 1 )` for all four bd/f422 combinations; 1 test case, 20
  assertions, 4 failed (`red_hbd_skip_444.log`).
- GREEN:
  - Focused test 1 case/20 assertions (`green_hbd_skip_444_l19.log`); full
    l19 50/50 cases, 186,430 assertions (`l19_after_hbd_skip444.log`); full l6
    577/577 cases, 1,499,074 assertions (`l6_after_hbd_skip444.log`); CLI 74/74
    cases, 951,267 assertions (`cli_after_hbd_skip444.log`).
  - `probe_hbd_skip444.py` (old = CLI from fa34c9c, new = current): 74 cases -
    10/12-bit 4:4:4 and 4:2:2 x ramp/checker/noise x qp 40/100/180/220 full
    chain at 64x64, 128x128 ramp/checker q100 full chain, checker cdef-only and
    deblock-only at qp 100, noise lossless full chain, plus 8-bit
    4:4:4/4:2:2 ramp/checker, 420_10 ramp and mono_10 checker controls; all
    old/new streams decoded by FFmpeg/libdav1d and libaom-av1 to their own
    encoder recon, lossless recon == source. 39 streams changed, all HBD
    4:4:4/4:2:2, mostly shrinking: e.g. 444_10 ramp q180 2,089 -> 757 bytes;
    422_10 ramp 128x128 q100 17,731 -> 5,155; 444_10 checker 128x128 q100
    6,640 -> 3,638; 444_10 noise q220 3,587 -> 1,903; 422_10 checker q40
    2,789 -> 738; small increases on 422_12 ramp q180 161 -> 164 and 422_12
    ramp 128x128 q100 409 -> 411. The 8-bit 4:4:4/4:2:2 controls, 4:2:0/mono
    HBD controls and all lossless HBD 4:4:4/4:2:2 cases are byte-identical
    (`probe_hbd_skip444.log`).
  - Re-run probes ALL_OK: `probe_hbd_cost.py` 68 PROBE_OK, `probe_hbd_tx.py`
    36 PROBE_OK, `probe_hbd_skip.py` 32 PROBE_OK, `probe_hbd_chroma_rerank.py`
    8 ALL_OK (5 differences, up from 3: the 4:4:4/4:2:2 HBD cases are now
    skip-coded), `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`,
    `probe_12bit_420_ldp.py`, `probe_mono12.py`, `probe_hbd_ldp_filters.py`
    ALL_OK, `probe_hbd_rerank_diff.py` 12 ALL_OK (12 differences),
    `probe_lossless_rerank.py` 24 ALL_OK (1 difference),
    `probe_8bit_chroma_rerank.py` 10 ALL_OK (10 differences)
    (`probes_after_hbd_skip444.log`).
  - Proof-matrix part 3 (936 cases, 500.5 s) and part 4 (1,392 cases, 753.9 s)
    re-run on the new code in isolated `--out` directories: both 0 failures
    (`size3_all_hbd_skip444.log`, `size4_all_hbd_skip444.log`).
  - Full Release CTest 25/25 in 267.56 s (`ctest_release_hbd_skip444.log`);
    full Debug ASan CTest 25/25 in 1076.46 s (`ctest_asan_hbd_skip444.log`);
    GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_hbd_skip444.log`).
- Evidence files: `build/n2_ref_probe/red_hbd_skip_444.log`,
  `build/n2_ref_probe/green_hbd_skip_444_l19.log`,
  `build/n2_ref_probe/probe_hbd_skip444.log`,
  `build/n2_ref_probe/probes_after_hbd_skip444.log`,
  `build/n2_ref_probe/size3_all_hbd_skip444.log`,
  `build/n2_ref_probe/size4_all_hbd_skip444.log`.

NAMED DEVIATION remaining for the HBD 4:4:4/4:2:2 low-delay P leaf: skip is
now decided on the HBD planes and emitted, but TX depth stays 0 (no depth-1
TX_32X32 luma search in the 4:4:4/4:2:2 leaf), the candidate set still comes
from the 8-bit-downshifted 4:2:0-proxy decision, and the lossy rate is the
emit-chain model (fullCost components with fixed TX chain), not the full
reference MDS1..MDS3 loop.


## 8-bit 4:4:4/4:2:2 low-delay P: fullCost-aligned re-rank rate, skip decision and skip-aware zero-MV chroma leaf (steering item 3, slice 5) (2026-12-31)

After slice 4 the HBD 4:4:4/4:2:2 leaf decided skip on the HBD planes, but
the 8-bit 4:4:4/4:2:2 leaf still forced skip=0, always coded a TX_64X64 luma +
TX_32X32 chroma residual, and scored lossy candidates with fastLumaRate +
coefficient bits only (no fastChromaRate, TX-size symbol bits, skip-factor bits
or no-coefficient arm).

- `src/l6_pipeline/inter_decision.h/.cpp`: `InterRerankInput` gains
  `int skipSearch`; `InterRerankResult` gains `candCoeffBits` and `candSkip`;
  `evaluateLossy8` reports `blockHasCoeff` (any eob > 0 across luma and chroma
  TUs). `cellTxSizeBits` (renamed from `hbdTxSizeBits`, shared by both re-ranks)
  supplies `getTxSizeBits` for the 64x64 cell's zero neighbor TX context.
  In `chooseInterCandidate` (lossy qindex > 0):
  - coded residual: rate = fastLumaRate + fastChromaRate + coeffBits +
    cellTxSizeBits(0, true) + skipFacBits[0][0];
  - zero coefficient: rate = fastLumaRate + fastChromaRate + skipFacBits[0][1],
    skip = 1 (reconstruction = prediction);
  - with skipSearch on a coded residual: skip rate = fastLumaRate +
    fastChromaRate + skipFacBits[0][1] (inter skip has no TX-size bits), chosen
    only when its RDCOST is strictly smaller.
  Lossless qindex == 0 keeps the real-plane prediction-SSE + trace totalRate
  (lossless) and WHT coefficient-bit (4:4:4/4:2:2) models.
- `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit 4:4:4/4:2:2 branch
  normalizes the proxy `skip`/`tx_depth` to 0, sets `rrIn.skipSearch = 1`, and
  copies `rr.candSkip[chosen8]` to `blk.block_mi.skip` and
  `F1FrameDecision.skip` (tx_depth stays 0).
- `src/l6_pipeline/pipeline.cpp`: `encodeFrameInterZeroMvChromaQ` computes
  `skip = qindex != 0 && searched && searchedDecision->block_mi.skip != 0`,
  passes the skip flag to `writeSearchedInterLeafSymbols` and the skip context
  to `writeSearchedInterLeafTxSize`, and runs the luma/chroma residual chains
  only in the `else if (!skip)` arm (recon stays the prediction when skip=1).
  Lossless qindex == 0 keeps the WHT chain with skip=0.
- The 8-bit deblock mi-grid and CDEF `blockSkip` grid already read
  `tileDecisions[t].block_mi.skip`.
- Tests: l19 `8-bit 4:4:4/4:2:2 low-delay P: zero-residual P frame is coded as
  skip` (64x64 4:4:4 and 4:2:2 8-bit; frame 1 source = frame-0 recon;
  F1FrameDecision.skip == 1, recon == source), `8-bit re-rank: lossy rate
  follows the reference fullCost components` (oracle getTxSizeBits +
  skipFacBits from fresh default inter rate tables, fullCost rate equality,
  fastChromaRate + 37, strict-< skip on a coded checkerboard residual) and
  `8-bit re-rank: zero-coefficient residual is coded as skip with the fullCost
  no-coeff rate`.

- RED: `test_forced_inter_driver.cpp(1676): ERROR: CHECK( d1.skip == 1u )`
  values `CHECK( 0 == 1 )` for f422=0 and 1 (`red_8bit_skip_444.log`); C2039
  `candSkip`/`candCoeffBits` (lines 2369, 2370, 2374, 2393, 2394) and
  `skipSearch` (line 2390) (`red_8bit_cost_build.log`).
- GREEN:
  - Focused 8-bit cost/skip tests 5 cases/98 assertions
    (`focused_8bit_cost.log`); full l19 53/53 cases, 186,498 assertions
    (`l19_after_8bit_cost.log`); full l6 577/577 cases, 1,499,074 assertions
    (`l6_after_8bit_cost.log`); CLI 74/74 cases, 951,267 assertions
    (`cli_after_8bit_cost.log`).
  - `probe_8bit_cost.py` (old = CLI from 022b972, new = current): 38 cases -
    8-bit 4:4:4 and 4:2:2 x ramp/checker/noise x qp 40/100/180/220 full chain
    at 64x64, 128x128 ramp/checker q100 full chain, checker cdef-only and
    deblock-only at qp 100, noise lossless full chain, plus 10-bit
    4:4:4/4:2:2 checker, 8-bit 4:2:0 ramp and mono checker controls; all
    old/new streams decoded by FFmpeg/libdav1d and libaom-av1 to their own
    encoder recon, lossless recon == source. 17 streams changed, all 8-bit
    4:4:4/4:2:2 and all shrinking: e.g. 444_8 ramp q180 6,060 -> 1,523 bytes;
    444_8 ramp q220 2,472 -> 744; 444_8 checker q180 1,907 -> 499; 444_8 noise
    q220 3,294 -> 1,015; 444_8 checker 128x128 q100 26,261 -> 25,069; 422_8
    ramp q180 3,314 -> 934; 422_8 checker q100 3,630 -> 904; 422_8 checker
    128x128 q100 12,739 -> 4,126; 422_8 checker cdef-only q100 3,459 -> 855;
    422_8 checker deblock-only q100 3,493 -> 1,832. 10-bit 4:4:4/4:2:2, 8-bit
    4:2:0/mono and lossless controls are byte-identical
    (`probe_8bit_cost.log`).
  - Re-run probes ALL_OK: `probe_hbd_skip444.py` 74 PROBE_OK,
    `probe_hbd_cost.py` 68 PROBE_OK, `probe_hbd_tx.py` 36 PROBE_OK,
    `probe_hbd_skip.py` 32 PROBE_OK, `probe_hbd_chroma_rerank.py` 8 (5
    differences), `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`,
    `probe_12bit_420_ldp.py`, `probe_mono12.py`, `probe_hbd_ldp_filters.py`
    ALL_OK, `probe_hbd_rerank_diff.py` 12 (12 differences),
    `probe_lossless_rerank.py` 24 (1 difference),
    `probe_8bit_chroma_rerank.py` 10 (10 differences)
    (`probes_after_8bit_cost.log`).
  - Proof-matrix part 3 (936 cases, 490.6 s) and part 4 (1,392 cases, 732.0 s)
    re-run on the new code in isolated `--out` directories: both 0 failures
    (`size3_all_8bitcost.log`, `size4_all_8bitcost.log`).
  - Full Release CTest 25/25 in 267.94 s (`ctest_release_8bit_cost.log`); full
    Debug ASan CTest 25/25 in 1078.77 s (`ctest_asan_8bit_cost.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_8bit_cost.log`).
- Evidence files: `build/n2_ref_probe/red_8bit_skip_444.log`,
  `build/n2_ref_probe/red_8bit_cost_build.log`,
  `build/n2_ref_probe/focused_8bit_cost.log`,
  `build/n2_ref_probe/probe_8bit_cost.log`,
  `build/n2_ref_probe/probes_after_8bit_cost.log`,
  `build/n2_ref_probe/size3_all_8bitcost.log`,
  `build/n2_ref_probe/size4_all_8bitcost.log`.

NAMED DEVIATION remaining for the 8-bit 4:4:4/4:2:2 low-delay P leaf: skip is
now decided and emitted with the fullCost-aligned lossy rate, but luma TX
depth stays 0 (no depth-1 TX_32X32 search on this leaf), the candidate set
still comes from the 8-bit 4:2:0-proxy decision, and the lossy rate is the
emit-chain model rather than the full reference MDS1..MDS3 loop.


## HBD 4:4:4/4:2:2 low-delay P TX-depth decision and depth-1 HBD zero-MV chroma leaf (steering item 1/3, slice 6) (2026-12-31)

After slice 4 the HBD 4:4:4/4:2:2 low-delay P leaf decided skip on the HBD
planes, but it still forced luma TX depth 0: `hrIn.txSearch` stayed 0, the
winner's `tx_depth` was overwritten to 0, and `encodeFrameInterZeroMvChromaHbd10Q`
always coded one TX_64X64 luma TU. `chooseInterHbdCandidate` already scored
both depths for any chroma geometry, so the decision existed but was not wired.

- `src/l19_encoder/forced_inter_driver.cpp`: the HBD 4:4:4/4:2:2 branch sets
  `hrIn.txSearch = 1`; the winner copies `hr.candHbdTxDepth[hbdChosen]` to
  `blk.block_mi.tx_depth`; `F1FrameDecision.txDepth` reports it (was 0).
  `tileDecisions[tileIndex] = blk` stores the signalled block, so the 10-bit
  deblock txDepth grid follows the emitted depth (the CDEF skip grid already
  follows the signalled skip).
- `src/l6_pipeline/pipeline.cpp`: `encodeFrameInterZeroMvChromaHbd10Q` derives
  `txDepth = (!skip && qindex != 0 && searched && searchedDecision->block_mi.tx_depth == 1) ? 1 : 0`
  and passes it to `writeSearchedInterLeafTxSize` (skip context unchanged).
  At depth 1 the luma residual is coded as four TX_32X32 DCT_DCT TUs in
  `txOrg[64x64][inter]` order: per-TU HBD forward transform, `quantizeFpHb`
  with `log_scale` 1, `writeBlockCoeffs` at `oy/4, ox/4`, and
  `invTxfm2dAddHb32x32` reconstruction into `reconY`. Depth 0 keeps the
  TX_64X64 compacted 32x32 token chain. Chroma TX_32X32 TUs are unchanged;
  lossless qindex == 0 and the 8-bit 4:4:4/4:2:2 leaf keep TX depth 0.
- Test: l19 `HBD 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a
  high-frequency P residual` (10/12-bit x 4:4:4/4:2:2, 64x64; frame 0 flat
  keyframe, frame 1 luma = frame-0 recon + 64x64 checkerboard +/-150*factor,
  chroma = frame-0 recon; asserts `F1FrameDecision.skip == 0`, `txDepth == 1`
  and the first two luma TU eobs are non-zero).

- RED: `test_forced_inter_driver.cpp(1737): ERROR: CHECK( d1.skip == 0u )`
  values `CHECK( 1 == 0 )` and `(1738): CHECK( d1.txDepth == 1u )` values
  `CHECK( 0 == 1 )` for all four bit-depth/format cases; 1 case, 20
  assertions, 8 failed (`red_hbd_tx_444.log`). On the depth-0-only leaf the
  Nyquist checkerboard energy lies outside the compacted 32x32 token domain,
  so skip won instead.
- GREEN:
  - Focused `HBD 4:4:4/4:2:2 low-delay P:*` 2 cases / 40 assertions
    (`green_hbd_tx_444_l19.log`); full l19 54/54 cases, 186,518 assertions
    (`l19_after_hbd_tx444.log`); full l6 577/577 cases, 1,499,074 assertions
    (`l6_after_hbd_tx444.log`); CLI 74/74 cases, 951,267 assertions
    (`cli_after_hbd_tx444.log`).
  - `probe_hbd_tx444.py` (old = CLI from 4ff783b, new = current): 72 cases -
    HBD 4:4:4/4:2:2 x 10/12-bit x ramp/checker/noise x qp 40/100/180/220 full
    chain at 64x64, 128x128 ramp/checker q100 full chain, checker cdef-only
    and deblock-only at qp 100, noise lossless full chain, plus 8-bit
    4:4:4/4:2:2 checker, 4:2:0/mono HBD and 8-bit controls; all old/new streams
    decoded by FFmpeg/libdav1d and libaom-av1 to their own encoder recon,
    lossless recon == source. 28 HBD 4:4:4/4:2:2 streams changed: e.g. 444_10
    checker q40 5,325 -> 3,284 bytes; 444_10 ramp q100 7,429 -> 5,617; 444_10
    noise q40 24,683 -> 31,145; 444_10 noise q100 16,920 -> 21,365; 444_12
    noise q40 25,979 -> 30,194; 422_10 checker q40 738 -> 2,033; 422_10 noise
    q40 13,295 -> 19,395; 422_12 noise q100 9,170 -> 11,788; 444_12 checker
    128x128 q100 994 -> 955; 444_12 checker deblock-only q100 328 -> 227.
    Some streams grow where depth 1 codes high-frequency coefficients the
    compacted depth-0 token domain dropped. 8-bit 4:4:4/4:2:2, HBD 4:2:0/mono
    and lossless controls are byte-identical (`probe_hbd_tx444.log`).
  - Re-run probes ALL_OK: `probe_8bit_cost.py` 38 PROBE_OK,
    `probe_hbd_skip444.py` 74 PROBE_OK, `probe_hbd_cost.py` 68 PROBE_OK,
    `probe_hbd_tx.py` 36 PROBE_OK, `probe_hbd_skip.py` 32 PROBE_OK,
    `probe_hbd_chroma_rerank.py` 8 (6 differences),
    `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`, `probe_12bit_420_ldp.py`,
    `probe_mono12.py`, `probe_hbd_ldp_filters.py` ALL_OK,
    `probe_hbd_rerank_diff.py` 12 (12 differences),
    `probe_lossless_rerank.py` 24 (1 difference),
    `probe_8bit_chroma_rerank.py` 10 (10 differences)
    (`probes_after_hbd_tx444.log`).
  - Proof-matrix part 3 (936 cases, 492.4 s) and part 4 (1,392 cases, 736.1 s)
    re-run on the new code in isolated `--out` directories: both 0 failures
    (`size3_all_hbd_tx444.log`, `size4_all_hbd_tx444.log`).
  - Full Release CTest 25/25 in 269.48 s (`ctest_release_hbd_tx444.log`); full
    Debug ASan CTest 25/25 in 1075.56 s (`ctest_asan_hbd_tx444.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_hbd_tx444.log`).
- Evidence files: `build/n2_ref_probe/red_hbd_tx_444.log`,
  `build/n2_ref_probe/green_hbd_tx_444_l19.log`,
  `build/n2_ref_probe/l19_after_hbd_tx444.log`,
  `build/n2_ref_probe/probe_hbd_tx444.log`,
  `build/n2_ref_probe/probes_after_hbd_tx444.log`,
  `build/n2_ref_probe/size3_all_hbd_tx444.log`,
  `build/n2_ref_probe/size4_all_hbd_tx444.log`.

NAMED DEVIATION remaining for the low-delay P 4:4:4/4:2:2 leaves: the HBD leaf
now decides and emits TX depth 0/1, but luma TX depth stays 0 on the 8-bit
4:4:4/4:2:2 leaf, both leaves' candidate sets still come from the
8-bit-downshifted 4:2:0-proxy decision, the lossy rate is the emit-chain model
rather than the full reference MDS1..MDS3 loop, and TX types stay DCT_DCT
only. On 4:2:0/mono the candidate set/ME/injection and trace-producing 8-bit
full-RD stage remain 8-bit.


## 8-bit 4:4:4/4:2:2 low-delay P TX-depth decision and depth-1 8-bit zero-MV chroma leaf (steering item 3, slice 7) (2026-12-31)

After slice 6 the HBD 4:4:4/4:2:2 leaf decided and emitted luma TX depth 0/1,
but the 8-bit 4:4:4/4:2:2 leaf still forced depth 0: `chooseInterCandidate` had
no TX-depth search, `evaluateLossy8` only scored the TX_64X64 compacted token
chain, the driver overwrote `tx_depth` to 0 after the re-rank, and
`encodeFrameInterZeroMvChromaQ` always coded one TX_64X64 luma TU.

- `src/l6_pipeline/inter_decision.h/.cpp`: `InterRerankInput` gains
  `int txSearch`; `InterRerankResult` gains `candTxDepth`. `evaluateLossy8`
  takes `int txDepth`; at depth 1 it scores four TX_32X32 DCT_DCT luma TUs in
  raster order (`fwdTxfm2d32x32`, `quantizeFp32x32`, `invTxfm2dAdd32x32`,
  per-TU `txbEstimateCoeffBits` with the level/context buffers cleared), beside
  the depth-0 TX_64X64 compacted chain; chroma TX_32X32 TUs are unchanged.
  In `chooseInterCandidate` (lossy qindex > 0) the candidate loop runs
  `td = 0..(in.txSearch ? 1 : 0)`, uses
  `cellTxSizeBits(me, td, c.refFrame[0], true)` for the chosen depth, applies
  the same no-coefficient / skipSearch arms per depth, and keeps the option
  with the cheaper RDCOST (skip reports depth 0). With txSearch off the
  depth-0 contract is unchanged; lossless qindex == 0 keeps the WHT model and
  depth 0.
- `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit 4:4:4/4:2:2 branch sets
  `rrIn.txSearch = 1`; the winner copies `rr.candTxDepth[chosen8]` to
  `blk.block_mi.tx_depth`; `F1FrameDecision.txDepth` reports it (was 0).
  `tileDecisions` stores the signalled block, so the 8-bit deblock txDepth grid
  (`deblockBlocks[t].txDepth = mi.tx_depth`) follows the emitted depth; the
  CDEF `blockSkip` grid already follows the signalled skip. The stale HBD
  deblock comment that still claimed the 4:4:4/4:2:2 leaf keeps
  skip=0/tx_depth=0 was corrected forward.
- `src/l6_pipeline/pipeline.cpp`: `encodeFrameInterZeroMvChromaQ` derives
  `txDepth = (!skip && qindex != 0 && searched && searchedDecision->block_mi.tx_depth == 1) ? 1 : 0`
  and passes it to `writeSearchedInterLeafTxSize`. At depth 1 the luma residual
  is coded as four TX_32X32 DCT_DCT TUs in `txOrg[64x64][inter]` order:
  `fwdTxfm2d32x32`, `quantizeFp32x32`, `writeBlockCoeffs` at `oy/4, ox/4`, and
  `invTxfm2dAdd32x32` reconstruction into `reconY`. Depth 0 keeps the
  TX_64X64 compacted token chain. Chroma TX_32X32 TUs are unchanged; lossless
  qindex == 0 keeps the 4x4 WHT chain with skip=0.
- Tests: l19 `8-bit 4:4:4/4:2:2 low-delay P: TX search picks depth 1 for a
  high-frequency P residual` (64x64 8-bit 4:4:4 and 4:2:2; frame 0 flat keyframe
  at 100; frame 1 luma = frame-0 recon + 64x64 checkerboard +/-70, chroma =
  frame-0 recon; asserts `F1FrameDecision.skip == 0`, `txDepth == 1`) and
  `8-bit re-rank: TX search picks depth 1 when four TX_32X32 TUs beat one
  TX_64X64` (oracle getTxSizeBits at depth 1 + skipFacBits from fresh default
  inter rate tables; asserts depth-0 contract with txSearch off, depth 1
  chosen with txSearch on, depth-1 rate equality, lower SSE/cost, RDCOST).

- RED: `test_forced_inter_driver.cpp(1791): ERROR: CHECK( d1.skip == 0u )`
  values `CHECK( 1 == 0 )` and `(1792): CHECK( d1.txDepth == 1u )` values
  `CHECK( 0 == 1 )` for both 8-bit formats; the unit test also failed on
  `rr.candTxDepth[0] == 1u` (0==1), `rr.candSse[0] < rr0.candSse[0]`
  (20068633 < 20068633), the depth-1 rate equality (642671 == 644908) and
  `rr.candCost[0] < rr0.candCost[0]`; 2 cases, 32 assertions, 12 failed
  (`red_8bit_tx_behavior.log`). Compile RED first: C2039 `candTxDepth` and
  `txSearch` (`red_8bit_tx_build.log`). On the depth-0-only leaf the
  checkerboard's Nyquist energy lies outside the compacted token domain, so
  skip won instead.
- GREEN:
  - Focused `8-bit 4:4:4/4:2:2 low-delay P:*` + `8-bit re-rank: TX search*`:
    3 cases / 42 assertions (`green_8bit_tx_l19.log`); full l19 56/56 cases,
    186,550 assertions (`l19_after_8bit_tx.log`); full l6 577/577 cases,
    1,499,074 assertions (`l6_after_8bit_tx.log`); CLI 74/74 cases, 951,267
    assertions (`cli_after_8bit_tx.log`).
  - `probe_8bit_tx.py` (old = CLI from d2743b4, new = current): 38 cases -
    8-bit 4:4:4/4:2:2 x ramp/checker/noise x qp 40/100/180/220 full chain at
    64x64, 128x128 ramp/checker q100 full chain, checker cdef-only and
    deblock-only at qp 100, noise lossless full chain, plus HBD 444_10/422_10
    checker, 420_8 ramp and mono_8 checker controls; all old/new streams decoded
    by FFmpeg/libdav1d and libaom-av1 to their own encoder recon, lossless
    recon == source. 18 eight-bit 4:4:4/4:2:2 streams changed: 444_8 checker
    q100 6,962 -> 4,069 bytes; 444_8 checker 128x128 q100 25,069 -> 15,787;
    444_8 checker cdef-only q100 6,906 -> 4,030; 444_8 checker deblock-only
    q100 6,932 -> 4,087; 444_8 ramp q40 21,773 -> 25,890; 444_8 noise q40
    21,959 -> 27,970; 444_8 noise q100 15,715 -> 20,035; 444_8 noise q180
    3,770 -> 4,457; 422_8 ramp q40 11,521 -> 15,774; 422_8 checker q40 6,085
    -> 9,257; 422_8 checker q100 904 -> 3,513; 422_8 noise q40 12,259 ->
    18,429; 422_8 noise q100 8,744 -> 13,263; 422_8 noise q180 2,272 ->
    2,921; 422_8 checker 128x128 q100 4,126 -> 12,960; 422_8 checker cdef-only
    q100 855 -> 3,525; 422_8 checker deblock-only q100 1,832 -> 3,544.
    Depth 1 wins where four TX_32X32 TUs carry high-frequency energy: q100
    checker streams shrink when the depth-0 leaf previously coded a blurrier
    residual, while q40/noise streams grow because depth 1 codes high-frequency
    coefficients the compacted depth-0 token domain dropped. HBD 4:4:4/4:2:2,
    8-bit 4:2:0/mono and lossless controls are byte-identical
    (`probe_8bit_tx.log`).
  - Re-run probes ALL_OK: `probe_hbd_tx444.py` 72 PROBE_OK,
    `probe_8bit_cost.py` 38 PROBE_OK, `probe_hbd_skip444.py` 74 PROBE_OK,
    `probe_hbd_cost.py` 68 PROBE_OK, `probe_hbd_tx.py` 36 PROBE_OK,
    `probe_hbd_skip.py` 32 PROBE_OK, `probe_hbd_chroma_rerank.py` 8 (6
    differences), `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`,
    `probe_12bit_420_ldp.py`, `probe_mono12.py`, `probe_hbd_ldp_filters.py`
    ALL_OK, `probe_hbd_rerank_diff.py` 12 (12 differences),
    `probe_lossless_rerank.py` 24 (1 difference),
    `probe_8bit_chroma_rerank.py` 10 (10 differences)
    (`probes_after_8bit_tx.log`).
  - Proof-matrix part 3 (936 cases, 506.1 s) and part 4 (1,392 cases, 757.7 s)
    re-run on the new code in isolated `--out` directories: both 0 failures
    (`size3_all_8bit_tx.log`, `size4_all_8bit_tx.log`).
  - Full Release CTest 25/25 in 268.75 s (`ctest_release_8bit_tx.log`); full
    Debug ASan CTest 25/25 in 1078.63 s (`ctest_asan_8bit_tx.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_8bit_tx.log`).
- Evidence files: `build/n2_ref_probe/red_8bit_tx_build.log`,
  `build/n2_ref_probe/red_8bit_tx_behavior.log`,
  `build/n2_ref_probe/green_8bit_tx_l19.log`,
  `build/n2_ref_probe/l19_after_8bit_tx.log`,
  `build/n2_ref_probe/probe_8bit_tx.log`,
  `build/n2_ref_probe/probes_after_8bit_tx.log`,
  `build/n2_ref_probe/size3_all_8bit_tx.log`,
  `build/n2_ref_probe/size4_all_8bit_tx.log`.

NAMED DEVIATION remaining for the low-delay P 4:4:4/4:2:2 leaves: both the HBD
and 8-bit leaves now decide and emit luma TX depth 0/1, but both leaves'
candidate sets still come from the 8-bit-downshifted 4:2:0-proxy decision, the
lossy rate is the emit-chain model rather than the full reference MDS1..MDS3
loop, and TX types stay DCT_DCT only. On 4:2:0/mono the candidate
set/ME/injection and trace-producing 8-bit full-RD stage remain 8-bit.


## Lossless low-delay P: fullCost lossless rate arms and skip=1 for zero-coefficient blocks (steering item 3, slice 8) (2026-12-31)

At lossless qindex == 0 every low-delay P emitter forced skip=0 and coded
4x4 WHT TUs even when the whole block had no coefficients, and the re-ranked
leaves priced lossless candidates with fastLumaRate + WHT coefficient bits
only. The reference does neither: `svt_aom_full_cost` (rd_cost.c:1372, 1409-1417)
charges fastLumaRate + fastChromaRate + skip_factor_bits at lossless as well
(`svt_aom_tx_size_bits`, :1754-1755, returns 0 bits for a lossless segment),
skips only through the no-coefficient arm (its skip comparison is gated on
`!svt_av1_is_lossless_segment`), and `mode_decision.c:3819` /
`adaptive_mv_pred.c:1463` set `block_mi.skip = !block_has_coeff`, so a
zero-coefficient block is signalled skip=1 with no coefficient symbols and
reconstruction stays the prediction.

- `src/l6_pipeline/inter_decision.cpp`: `losslessTuBits` reports whether any
  4x4 WHT TU has a non-zero level; `estimateLosslessBits8` and
  `estimateLosslessBitsHbd` return that as `blockHasCoeff`. In both
  `chooseInterCandidate` and `chooseInterHbdCandidate` the lossless arm now
  uses the shared fullCost base terms (fastLumaRate + fastChromaRate and the
  skip-factor bits):
  - coded residual: skip=0, rate = fastLumaRate + fastChromaRate + coefficient
    bits + skipFacBits[0][0];
  - zero-coefficient block: skip=1, rate = fastLumaRate + fastChromaRate +
    skipFacBits[0][1], coefficient bits dropped (the per-TU txb-skip estimate
    is not coded when the block is skip); sse stays 0 and tx depth stays 0.
- `src/l6_pipeline/pipeline.cpp` (lossless skip-aware emission):
  - `encodeFrameInterQ` (8-bit 4:2:0/mono): removed the forced
    `if (qindex == 0) carrySkip = 0;`; the existing symbol writer already
    carries skip, and the `qindex == 0` branch now emits the luma/chroma WHT
    TU loops only when `carrySkip == 0` (recon stays the prediction when
    skip=1).
  - `encodeHbd10InterLeaf` (HBD 4:2:0/mono): `skip = block_mi.skip != 0` for
    all qindex; the `qindex == 0` branch runs the HBD WHT loops only when
    `!skip`.
  - `encodeFrameInterZeroMvChromaQ` and `encodeFrameInterZeroMvChromaHbd10Q`
    (8-bit and HBD 4:4:4/4:2:2): `skip = searched && block_mi.skip != 0` for
    all qindex; the `qindex == 0` branch runs the WHT loops only when `!skip`.
  - Lossless tx depth stays 0 and no tx-size symbol is written at qindex == 0
    (ONLY_4X4 derivation), matching the reference lossless emission.
- Tests: l19 `lossless low-delay P: zero-residual P frame is coded as skip`
  (8-bit 4:4:4/4:2:2 and 4:2:0/mono; 10/12-bit 4:2:0/mono and 4:4:4/4:2:2;
  flat keyframe, P source = frame-0 recon; asserts F1FrameDecision.skip == 1
  and recon == source). Updated the two lossless oracle tests to the fullCost
  lossless arms: `8-bit re-rank: lossless 4:4:4/4:2:2 candidates are scored by
  real-plane WHT bits` and `HBD re-rank: lossless 4:4:4/4:2:2 candidates are
  scored by real-plane WHT bits` (fastChromaRate set per candidate; zero-MV
  candidate with a coded chroma residual: skip=0 and rate = fastLumaRate +
  fastChromaRate + bits + skipFacBits[0][0]; exact-prediction candidate with no
  coefficients: skip=1 and rate = fastLumaRate + fastChromaRate +
  skipFacBits[0][1]).

- RED: `test_forced_inter_driver.cpp(1735): ERROR: CHECK( d1.skip == 1u )`
  values `CHECK( 0 == 1 )` for the 8-bit 4:4:4/4:2:2 cases, `(1822)` for the
  10/12-bit 4:4:4/4:2:2 cases and `(1858)` for the 10/12-bit 4:2:0/mono
  cases; 1 case, 72 assertions, 10 failed (`red_lossless_skip_behavior.log`).
  The 8-bit 4:2:0/mono loop already reported skip=1 from the 8-bit full-RD
  decision but its emitter forced skip=0, which the same slice fixed.
- GREEN:
  - Full l19 57/57 cases, 186,646 assertions (`l19_after_lossless_skip.log`);
    full l6 577/577 cases, 1,499,074 assertions
    (`l6_after_lossless_skip.log`); CLI 74/74 cases, 951,267 assertions
    (`cli_after_lossless_skip.log`).
  - `probe_lossless_skip.py` (old = CLI from b8c8cf8, new = current): 22
    static lossless cases (420_8/mono_8/420_10/mono_10/420_12 and
    444_8/422_8/444_10/422_10/444_12/422_12 x checker/ramp; 2 identical
    frames, gop 4) plus 6 moving lossless controls (420_8, 444_8, 422_8,
    420_10, 444_10, 422_10). All old/new streams decoded by FFmpeg/libdav1d
    and libaom-av1 to their own encoder recon, and recon == source for every
    lossless case. All 22 static streams changed (P frame is now skip=1):
    2-frame OBU and P-frame bytes e.g. 444_8 checker 8,701 -> 8,698 (P 18 ->
    15); 422_8 checker 6,104 -> 6,101 (P 18 -> 15); 444_10 checker 8,703 ->
    8,700 (P 18 -> 15); 420_10 ramp 2,820 -> 2,817 (P 18 -> 15); 420_8 checker
    4,791 -> 4,788 (P 18 -> 15); mono_8 checker 3,377 -> 3,376 and mono_10
    checker 3,377 -> 3,376 (P 16 -> 15); 420_12 checker 4,795 -> 4,792 (P 18
    -> 15). The 6 moving lossless controls are byte-identical
    (`probe_lossless_skip.log`).
  - Re-run probes ALL_OK: `probe_8bit_tx.py` 38 PROBE_OK,
    `probe_hbd_tx444.py` 72 PROBE_OK, `probe_8bit_cost.py` 38 PROBE_OK,
    `probe_hbd_skip444.py` 74 PROBE_OK, `probe_hbd_cost.py` 68 PROBE_OK,
    `probe_hbd_tx.py` 36 PROBE_OK, `probe_hbd_skip.py` 32 PROBE_OK,
    `probe_hbd_chroma_rerank.py` 8 (6 differences),
    `probe_ldp_hbd_chroma.py`, `probe_12bit_ldp.py`, `probe_12bit_420_ldp.py`,
    `probe_mono12.py`, `probe_hbd_ldp_filters.py` ALL_OK,
    `probe_hbd_rerank_diff.py` 12 (12 differences),
    `probe_lossless_rerank.py` 24 (1 difference),
    `probe_8bit_chroma_rerank.py` 10 (10 differences)
    (`probes_after_lossless_skip.log`).
  - Proof-matrix part 3 (936 cases, 508.3 s) and part 4 (1,392 cases, 759.1 s)
    re-run on the new code in isolated `--out` directories: both 0 failures
    (`size3_all_lossless_skip.log`, `size4_all_lossless_skip.log`).
  - Full Release CTest 25/25 in 268.40 s (`ctest_release_lossless_skip.log`);
    full Debug ASan CTest 25/25 in 1075.07 s
    (`ctest_asan_lossless_skip.log`); GATE unchanged (920,796 B / 442 lines,
    SHA-256 6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_lossless_skip.log`).
- Evidence files: `build/n2_ref_probe/red_lossless_skip_behavior.log`,
  `build/n2_ref_probe/l19_after_lossless_skip.log`,
  `build/n2_ref_probe/probe_lossless_skip.log`,
  `build/n2_ref_probe/probes_after_lossless_skip.log`,
  `build/n2_ref_probe/size3_all_lossless_skip.log`,
  `build/n2_ref_probe/size4_all_lossless_skip.log`.

NAMED DEVIATION remaining: the low-delay P leaves now decide skip and emit
skip=1 for zero-coefficient blocks at lossless qindex == 0 as well as at lossy
qindex > 0, with the fullCost rate arms and TX depth 0/1 for lossy; both
4:4:4/4:2:2 leaves' candidate sets still come from the 8-bit-downshifted
4:2:0-proxy decision, the lossy rate is the emit-chain model rather than the
full reference MDS1..MDS3 loop, and TX types stay DCT_DCT only. On 4:2:0/mono
the candidate set/ME/injection and trace-producing 8-bit full-RD stage remain
8-bit.


## One-pass CBR rate control for 10-bit and 12-bit sessions (P4-12g) (2026-12-31)

One-pass CBR was refused for every high-bit-depth session
(`av1_gpu_enc_create`: `bitrate rate control is 8-bit only (P4-12b)`), and the
HBD low-delay P path needs the fixed-qp 8-bit proxy lambda rather than the
pick's MD lambda. The l15 pick entries already take the session bit depth, so
the slice is the create-surface removal plus the correct lambda on the HBD
low-delay P path, with the CLI help text fixed forward.

- `src/l20_api/av1_gpu_enc.cpp`:
  - create: removed the `if (cfg->bit_depth != 8)` bitrate refusal; one-pass
    CBR now covers 8/10/12-bit sessions.
  - `emitLowDelayFrame`: the P-frame CBR branch stores the pick's lambda in
    `pickedLambda` and uses `frameLambda = (bit_depth >= 10) ?
    lowDelayPFullLambda(frameQIdx) : pickedLambda`. The HBD low-delay P path
    runs the 8-bit-downshifted proxy decision (`in.fullLambda`) plus the
    qindex-derived HBD re-rank lambda, so the proxy must see the fixed-qp
    value; the 8-bit path keeps the pick's MD lambda unchanged.
- `tools/cli/cli_main.cpp`: `--bitrate` help now reads one-pass CBR rate
  control (P4-12b / P4-12c / P4-12g) for 8/10/12-bit single-frame, all-intra
  multi-frame and low-delay P (it previously said 8-bit keyframes only and
  low-delay P RC is F1).
- Tests (`tools/cli/tests/test_cli.cpp`):
  - new `P4-12g: CLI --bitrate one-pass CBR 10-bit and 12-bit keyframe ==
    --qp picked-q stream`: 10-bit 128x128 4:2:0 and 12-bit 64x64 4:4:4, 1 Mbps
    vs `--qp 16`, byte-identical; also pins 12-bit 4:2:0 and 10-bit 4:4:4
    keyframe streams against `--qp 16`.
  - new `P4-12g: CLI --bitrate low-delay P 10-bit produces an RC-regulated
    stream`: 4-frame 128x128 10-bit 4:2:0 noise, `--gop 4 --bitrate 1000000`
    exits 0 and differs from `--gop 4 --qp 100`.
  - `P4-12b: --bitrate usage errors + create refusals`: the 10-bit refusal
    expectation is removed (the remaining refusals are the usage errors and
    the crf/preset create refusals); header comment updated.

- RED (pre-slice code; tests originally named P4-12e, renamed P4-12g before
  commit because P4-12e is the CRF design label):
  - `red_hbd_cbr_behavior.log`: `av1_gpu_cli: encode error: bitrate rate
    control is 8-bit only (P4-12b)` (twice);
    `test_cli.cpp(4666)` case, `(4676) REQUIRE_EQ( runCli({... "--bitrate",
    "1000000"}), 0 )` values `REQUIRE_EQ( 4, 0 )`;
    `test_cli.cpp(4722)` low-delay P case, `(4731) REQUIRE_EQ( runCli({...
    "--gop", "4", "--bitrate", "1000000"}), 0 )` values `REQUIRE_EQ( 4, 0 )`;
    2 cases, 6 assertions, 2 failed.
- GREEN:
  - Focused: `P4-12g:*,P4-12b:*` 4 cases, 48,470 assertions
    (`green_hbd_cbr_cli.log`).
  - Full CLI 76/76 cases, 958,142 assertions (`cli_after_hbd_cbr.log`); full
    l19 57/57 cases, 186,646 assertions (`l19_after_hbd_cbr.log`); full l6
    577/577 cases, 1,499,074 assertions (`l6_after_hbd_cbr.log`).
  - `probe_hbd_cbr.py` 46 cases ALL_OK (`probe_hbd_cbr.log`):
    - keyframes, 128x128 ramp, 8 formats (420/444/422/mono x 10/12-bit) x
      bitrates 1,000,000 / 50,000 / 20,000: all exit 0, both decoders match
      recon; every 1,000,000 stream is byte-identical to `--qp 16`; the
      10-bit 4:2:0 keyframe at 50,000 is byte-identical to the picked
      `--qp 93` stream (OBU 3,164 B); at 20,000 the streams are smaller and
      differ from q16.
    - low-delay P, 128x128, 4 frames, gop 4, 9 cases (10-bit 4:2:0 ramp and
      noise, 10-bit 4:4:4/4:2:2/mono ramp, 12-bit 4:2:0/4:4:4/4:2:2/mono
      ramp) x bitrates 1,000,000 / 50,000: all exit 0, both decoders match
      recon; every 1,000,000 stream is byte-identical to `--gop 4 --qp 16`;
      every 50,000 stream differs from both `--qp 16` and `--qp 100` (the
      per-frame picks regulate; they are not a single constant qindex).
    - all-intra multi-frame, 4 frames, 10-bit 4:2:0/4:4:4 and 12-bit
      4:2:0/4:4:4 at 1,000,000: byte-identical to `--qp 16`, both decoders
      match recon.
  - Re-run probes ALL_OK (`probes_after_hbd_cbr.log`).
  - Proof-matrix part 3 (936 cases, 502.4 s) and part 4 (1,392 cases,
    755.7 s) re-run on the new code in isolated `--out` directories: both
    0 failures (`size3_all_hbdcbr.log`, `size4_all_hbdcbr.log`).
  - Full Release CTest 25/25 in 270.44 s (`ctest_release_hbdcbr.log`); full
    Debug ASan CTest 25/25 in 1099.47 s (`ctest_asan_hbdcbr.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_hbdcbr.log`).
- Evidence files: `build/n2_ref_probe/red_hbd_cbr_behavior.log`,
  `build/n2_ref_probe/green_hbd_cbr_cli.log`,
  `build/n2_ref_probe/probe_hbd_cbr.log`,
  `build/n2_ref_probe/probes_after_hbd_cbr.log`,
  `build/n2_ref_probe/size3_all_hbdcbr.log`,
  `build/n2_ref_probe/size4_all_hbdcbr.log`.

NAMED DEVIATION remaining: one-pass CBR is available for 8/10/12-bit
keyframes, all-intra multi-frame and low-delay P, but it is still the
single-pass pick with the reference CBR floor (default min_qp 4, qindex floor
16) and no two-pass/VBR or lookahead; CRF (P4-12e) stays refused because it
needs the TPL r0 state and two-pass (P4-12f) stays deferred. The HBD low-delay
P CBR stream is the fixed-qp stream at the per-frame picked qindex (the HBD
re-rank uses the qindex-derived lambda, not the picked MD lambda); the
candidate set/ME/injection and trace-producing 8-bit full-RD stage remain
8-bit, as named in slices 1-8.


## Stateful one-pass CBR buffer feedback for low-delay P (P4-12h) (2026-12-31)

The per-call CBR pick entries rebuilt the RC state every frame: the buffer
level never saw the bits actually spent, the P-frame target was independent of
the stream history and the low-delay P CBR stream was the fixed-qp stream at
the picked qindex (measured at 1 Mbps: the 8-frame 128x128 8-bit ramp 44,022 B
and the 8-frame 10-bit noise 150,930 B, both byte-identical to --qp 16; the
4-frame 8-bit ramp 21,998 B / 1.32 Mbps and the 4-frame 10-bit noise 65,590 B /
1.40 Mbps against a 1 Mbps target). The reference keeps one RATE_CONTROL /
rc_cfg / ppcs state for the stream: svt_av1_rc_init seeds it once
(rc_process.c:498-536), every frame's target reads the carried buffer level,
and after each coded frame svt_av1_rc_postencode_update +
svt_aom_update_rc_counts fold the actual bits into the buffer level,
rate-correction factors, q history and rolling/total monitors
(rc_vbr_cbr.c:1563-1629, rc_process.c:568-590).

- `src/l15_rc/rc_wiring.h/.cpp`:
  - `CbrSession` holds the carried `RcControl`, `RcConfig`, `PcsCarrier`,
    `RcIntervalParamCarrier` and the frame-updated counter.
  - `cbrSessionInit` runs the keyframe carrier build + rc_init once; the CBR
    `RcConfig` now uses the reference-resolved defaults: under_shoot_pct = 25
    and over_shoot_pct = 25 for CBR (enc_handle.c:4539-4549), buffer sizes
    starting/optimal/maximum = 600/600/1000 ms (enc_settings.c:981-983). The
    earlier 500/1000/2000 ms seeds and zero shoot pcts left the P-frame target
    independent of the carried buffer level. Keyframe CBR picks are unchanged
    (measured byte-identical old vs new for 420_8/420_10/444_10/420_12 at
    1 Mbps / 50 kbps / 20 kbps).
  - `cbrSessionPickKeyframe` picks over the carried state;
    `cbrSessionPickPframe` sets the inter carrier, computes the P-frame target
    from the carried buffer level (`calcPframeTargetSizeOnePassCbr`), runs
    `rcPickQAndBoundsNoStatsCbr` over the single-LAST reference view and
    assigns the MD lambda over the same state.
  - `cbrSessionPostEncode` sets the frame's actual coded bits
    (`pcs.totalNumBits`), qindex and frame-type carriers and runs
    `postencodeUpdate` + `updateRcCounts`.
  - The stateless `pickKeyframeQindexCbr` / `pickPframeQindexAndLambdaCbr`
    entries remain for the keyframe-only/all-intra CBR surface and the unit
    pins.
- `src/l20_api/av1_gpu_enc.cpp`:
  - `Av1GpuEnc` gains the `CbrSession` + `cbrStateful` flag. Create seeds the
    session for `bitrate != 0 && gop_size > 1` and takes the keyframe qindex
    from `cbrSessionPickKeyframe`; keyframe-only/all-intra CBR keeps the
    stateless single pick.
  - `emitLowDelayFrame` picks every frame (keyframes after frame 0 included)
    from the carried session; after each emitted frame (HBD and 8-bit
    branches) `cbrSessionPostEncode` folds `out.size() * 8` actual coded bits
    into the state. The P lambda rule is unchanged (8-bit consumes the pick's
    MD lambda; HBD uses the fixed-qp proxy lambda `lowDelayPFullLambda`).
- Fix-forwards in the same slice:
  - `av1_gpu_enc.cpp`: the CRF create refusal message is restored to the
    P4-12e design label. The P4-12g label cleanup in `0f78ce1` had renamed
    the CRF message to P4-12g; P4-12e is CRF (still refused) and P4-12g is
    the HBD CBR slice. Regression test `P4-12e: CRF create refusal names the
    P4-12e design label`.
  - `tools/cli/cli_main.cpp`: the help text is corrected for the landed
    surface. `-i` now lists 8/10/12-bit 4:2:0/mono/4:4:4/4:2:2, the generic
    keyframe grid, all-intra multi-frame and low-delay P on the 64x64 tile
    grid (up to 128 tiles); `--gop` describes the searched 4:4:4/4:2:2 leaf
    and the 8-bit-downshifted + real-plane HBD re-rank for 10/12-bit
    4:2:0/mono instead of the old zero-MV 4:4:4/4:2:2 wording; `--deblock`,
    `--cdef` and `--restoration` list 8/10/12-bit and 4:2:0/mono/4:4:4/4:2:2;
    `--bitrate` mentions the carried session; `--tiles` describes
    power-of-two uniform grids and the low-delay P 64x64 tile grid.
- Tests:
  - l15 `stateful CBR session carries the buffer level and q history across
    low-delay P frames`: before any frame is coded the carried P pick equals
    the stateless entry (`q1 == q1Fresh`, same lambda); after two 70,000-bit
    overshoots of the 33,333-bit average target at 1 Mbps the next carried
    pick rises above the q16 floor (`q2 > q1`); a fresh session keeps the
    floor.
  - CLI `P4-12h: CLI --bitrate low-delay P CBR regulates away from the
    fixed-qp floor`: 8-frame 10-bit 4:2:0 noise and 8-frame 8-bit 4:2:0 ramp
    at `--gop 4 --bitrate 1000000` differ from and are smaller than the
    `--qp 16` stream.
  - CLI `P4-12e: CRF create refusal names the P4-12e design label`.

- RED:
  - l15 build: `test_rc_wiring.cpp(217): error C2039: 'CbrSession': is not a
    member of 'l15_rc'` and the missing `cbrSessionInit` /
    `cbrSessionPickKeyframe` identifiers (`red_cbr_state_l15_build.log`).
  - CLI behavior (`red_cbr_state_behavior.log`): CRF label test
    `why.find("P4-12e")` failed and `why.find("P4-12g")` returned 35; the
    stateful test's `CHECK( bw != q16 )` failed with 65,590 vs 65,590 B
    (4-frame 10-bit noise) and 21,998 vs 21,998 B (4-frame 8-bit ramp), and
    on the final 8-frame fixtures the old CLI's CBR streams equaled --qp 16:
    10-bit noise 8f 150,930 B, 8-bit ramp 8f 44,022 B.
- GREEN:
  - Focused `P4-12e: CRF*,P4-12h:*` 2 cases / 20 assertions
    (`green_cbr_state_cli.log`); all rate-control CLI tests
    `P4-12b:*,P4-12c:*,P4-12d:*,P4-12g:*,P4-12h:*,P4-12e: CRF*` 6 cases /
    48,490 assertions (`green_cbr_state_cli_rc.log`).
  - Full l15 311/311 cases, 31,606 assertions (`l15_after_cbr_state.log`);
    full CLI 78/78 cases, 958,162 assertions (`cli_after_cbr_state.log`);
    full l19 57/57, 186,646 (`l19_after_cbr_state.log`); full l6 577/577,
    1,499,074 (`l6_after_cbr_state.log`).
  - `probe_cbr_state.py` 47 cases ALL_OK (`probe_cbr_state.log`); old = CLI
    from `0f78ce1` (`av1_gpu_cli_pre_cbr_state.exe`), new = current:
    - 12 keyframe cases (420_8/420_10/444_10/420_12 x 1 Mbps/50 kbps/20 kbps):
      all byte-identical old vs new, both decoders decode to recon.
    - 9 low-delay P formats x 3 bitrates (128x128, 4 frames, gop 4, ramp).
      Both decoders (FFmpeg/libdav1d and libaom-av1) decode every new stream
      to the encoder recon; old/new stream bytes:
      420_8: 1M 21,998 -> 21,998 (1,319.9 kbps, q16 floor unchanged);
      300k 20,384 -> 16,976 (1,223.0 -> 1,018.6); 50k 10,330 -> 6,972
      (619.8 -> 418.3).
      420_10: 1M 32,308 -> 28,503 (1,938.5 -> 1,710.2); 300k 24,363 ->
      13,418 (1,461.8 -> 805.1); 50k 3,282 -> 6,840 (196.9 -> 410.4).
      444_10: 1M 76,926 -> 55,982 (4,615.6 -> 3,358.9); 300k 59,121 ->
      37,181 (3,547.3 -> 2,230.9); 50k 9,225 -> 14,773.
      422_10: 1M 50,314 -> 39,470; 300k 38,354 -> 22,844; 50k 5,339 ->
      11,763.
      mono_10: 1M 19,242 -> 18,797; 300k 14,202 -> 8,012; 50k 1,656 ->
      3,126.
      420_12: 1M 546 -> 546 (32.8 kbps, unchanged); 300k 429 -> 496; 50k
      254 -> 297. 444_12: 1M 1,093 -> 1,093; 300k 825 -> 1,052; 50k 416 ->
      497. 422_12: 1M 725 -> 725; 300k 573 -> 680; 50k 309 -> 369.
      mono_12: 1M 319 -> 319; 300k 253 -> 285; 50k 174 -> 186.
    - 8 extra cases: 8-bit 8-frame ramp at 1M 44,022 -> 43,911 (1,320.7 ->
      1,317.3 kbps) and at 700k 44,022 -> 40,919 (1,320.7 -> 1,227.6);
      10-bit noise 4f at 1M 75,250 -> 55,232 (4,515.0 -> 3,313.9), 300k
      57,986 -> 31,350 (3,479.2 -> 1,881.0), 50k 21,674 -> 12,969 (1,300.4
      -> 778.1); 8-bit noise 4f at 1M 23,270 -> 23,270 (unchanged), 300k
      21,457 -> 17,912 (1,287.4 -> 1,074.7), 50k 11,173 -> 7,373 (670.4 ->
      442.4).
    - The 1 Mbps floor cases are unchanged where the qindex-16 floor is
      still selected (8-bit 4f, 12-bit); the carried buffer feedback moves
      the binding and 10-bit cases and the later P frames.
  - Fixed-qp probes re-run ALL_OK (`probes_after_cbr_state.log`).
  - Proof-matrix part 3 (936 cases, 525.5 s) and part 4 (1,392 cases,
    784.3 s) re-run on the new code in isolated `--out` directories: both
    0 failures (`size3_all_cbr_state.log`, `size4_all_cbr_state.log`).
  - Full Release CTest 25/25 in 279.17 s (`ctest_release_cbr_state.log`);
    full Debug ASan CTest 25/25 in 1114.19 s (`ctest_asan_cbr_state.log`);
    GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_cbr_state.log`).
- Evidence files: `build/n2_ref_probe/red_cbr_state_behavior.log`,
  `build/n2_ref_probe/red_cbr_state_l15_build.log`,
  `build/n2_ref_probe/green_cbr_state_cli.log`,
  `build/n2_ref_probe/green_cbr_state_cli_rc.log`,
  `build/n2_ref_probe/probe_cbr_state.log`,
  `build/n2_ref_probe/probes_after_cbr_state.log`,
  `build/n2_ref_probe/size3_all_cbr_state.log`,
  `build/n2_ref_probe/size4_all_cbr_state.log`.

NAMED DEVIATION remaining: the stateful session carries the reference
rc_init/post-encode state for low-delay P, but the actual coded bits are the
emitted frame OBU bytes (out.size() * 8) rather than the reference
ppcs->total_num_bits, the reference's per-frame recode loop
(recode_loop_update_q / the GF-ARF recode pass) is not run, and the
low-delay P structure is the port's forced single-reference LAST LD-CQP chain
(no hierarchical mini-GoP), so the picked qindex sequence is not expected to
match the reference encoder frame-for-frame; the regulation direction and the
carried-state arithmetic are the reference ones. Keyframe-only and all-intra
CBR still use the stateless single pick (the reference also forces frame 0's
qindex on the all-intra CBR surface). CRF (P4-12e) still needs the TPL r0
state and stays refused; two-pass (P4-12f) stays deferred; one-pass VBR is not
wired. The codec deviations of slices 1-9 are unchanged.


## CBR tuning knobs exposed through the C ABI and CLI (P4-12i) (2026-12-31)

The one-pass CBR wiring hardcoded the reference's resolved rate-control
tuning: under_shoot_pct 25, over_shoot_pct 25, max_intra_bitrate_pct 300 and
max_inter_bitrate_pct 0 (enc_handle.c:4539-4549, enc_settings.c:978-979). The
reference exposes these as --undershoot-pct / --overshoot-pct /
--max-intra-bitrate-pct / --max-inter-bitrate-pct (enc_settings.c:2264-2268);
CuSV1 had no way to set them through the C ABI or the CLI.

- `src/l20_api/include/cusv1/av1_gpu_enc.h`: `Av1GpuCfg` gains
  `undershoot_pct`, `overshoot_pct`, `max_intra_bitrate_pct`,
  `max_inter_bitrate_pct`. 0 = unset -> the reference-resolved defaults
  (25 / 25 / 300 / 0). Explicit ranges: under/overshoot 1..100 (0 is the unset
  sentinel, so the reference's zero-tolerance setting is not expressible),
  max-intra 1..1000, max-inter 1..100 (0 = the reference default of no inter
  cap). They are CBR-only options: create refuses them when `bitrate == 0`.
- `src/l15_rc/rc_wiring.h/.cpp`: the four knobs thread through
  `pickKeyframeQindexCbr`, `pickPframeQindexCbr`,
  `pickPframeQindexAndLambdaCbr` (four trailing parameters after the QP
  bounds; defaults 25/25/300/0) and `cbrSessionInit` (stored in the carried
  session's RcConfig). The builders now set the reference defaults
  explicitly. The picks override the RcConfig fields after building, so the
  keyframe target clamp (`rcClampIframeTargetSize` reads max_intra), the
  P-frame target (`calcPframeTargetSizeOnePassCbr` reads under/over and
  max_inter) and the carried session's per-frame targets all consume them.
- `src/l20_api/av1_gpu_enc.cpp`: create validates the ranges and the
  CBR-only rule, resolves 0 to the reference defaults into
  `rcUnderShootPct` / `rcOverShootPct` / `rcMaxIntraBitratePct` /
  `rcMaxInterBitratePct`, and passes them to the create-time picks and the
  stateless per-frame picks; the stateful session takes them at init.
- `tools/cli/cli_main.cpp`: new options `--undershoot-pct N`,
  `--overshoot-pct N`, `--max-intra-bitrate-pct N`,
  `--max-inter-bitrate-pct N`, plus `parsePct`; usage errors (exit 2) for
  non-integers, out-of-range values and for any tuning option without
  `--bitrate`. Help text documents the options and defaults.
- Tests:
  - l15 `cbr tuning: max intra bitrate pct caps the keyframe target and moves
    the pick`: 10-bit 128x128 keyframe at 1 Mbps picks q16 with the defaults;
    with max_intra_bitrate_pct 100 the keyframe target drops from the
    2x-average max_frame_bandwidth clamp (66,666 bits) to the 33,333-bit
    average and the pick moves above the floor; passing the explicit
    reference defaults 25/25/300/0 equals the default calls for the keyframe
    and P picks and the lambda.
  - CLI `P4-12i: CLI --bitrate CBR tuning knobs and usage refusals`:
    keyframe 1 Mbps default vs `--max-intra-bitrate-pct 100` differ and the
    capped stream is smaller; low-delay P 10-bit noise 8 frames at 1 Mbps
    default vs `--undershoot-pct 100` and `--max-inter-bitrate-pct 50` differ;
    usage refusals for 101 / 1001 / 101 / non-integer / without `--bitrate`.

- RED:
  - l15 build: `test_rc_wiring.cpp(267): error C2660:
    'l15_rc::pickKeyframeQindexCbr': function does not take 12 arguments`;
    `(272)` same; `(279)` `pickPframeQindexAndLambdaCbr` does not take 14
    arguments (`red_cbr_tuning_l15_build.log`).
  - CLI behavior (`red_cbr_tuning_behavior.log`): the P4-12i test
    `REQUIRE_EQ(runCli({... "--max-intra-bitrate-pct", "100"}), 0)` failed
    with values `2` vs `0`; stderr `av1_gpu_cli: unknown argument:
    --max-intra-bitrate-pct`.
- GREEN:
  - Focused `P4-12i:*` 1 case / 27 assertions (`green_cbr_tuning_cli.log`);
    full l15 312/312 cases, 31,611 assertions (`l15_after_cbr_tuning.log`);
    full CLI 79/79 cases, 958,189 assertions (`cli_after_cbr_tuning.log`);
    full l19 57/57, 186,646 (`l19_after_cbr_tuning.log`); full l6 577/577,
    1,499,074 (`l6_after_cbr_tuning.log`).
  - `probe_cbr_tuning.py` 8 cases ALL_OK (`probe_cbr_tuning.log`); every
    tuned stream decodes with both FFmpeg/libdav1d and libaom-av1 to the
    encoder recon:
    - keyframes 10-bit 128x128 ramp: at 1 Mbps default 6,654 B (the P4-12h
      baseline size), explicit `--max-intra-bitrate-pct 300` byte-identical
      to default, `--max-intra-bitrate-pct 100` 6,525 B (smaller, differs);
      at 50 kbps default 3,164 B, explicit default identical,
      `--max-intra-bitrate-pct 100` 1,517 B.
    - low-delay P 420_10 4-frame ramp: 1M default 28,503 B (baseline),
      `--undershoot-pct 100` 28,503 B (non-binding: the deficit is inside
      the default 25 percent window), `--max-inter-bitrate-pct 50` 20,601 B;
      300k default 13,418 B, under100 13,393 B, inter50 11,287 B; 50k
      default 6,840 B, under100 6,101 B, inter50 4,369 B.
    - low-delay P 420_10 noise 8 frames 1M: default 78,137 B, under100
      75,226 B, inter50 58,564 B.
    - 8-bit 420_8 4-frame ramp defaults reproduce the baseline: 300k
      16,976 B, 50k 6,972 B.
  - Fixed-qp probes re-run ALL_OK (`probes_after_cbr_tuning.log`).
  - Proof-matrix part 3 (936 cases, 514.7 s) and part 4 (1,392 cases,
    769.2 s) re-run on the new code in isolated `--out` directories: both
    0 failures (`size3_all_cbr_tuning.log`, `size4_all_cbr_tuning.log`).
  - Full Release CTest 25/25 in 279.09 s (`ctest_release_cbr_tuning.log`);
    full Debug ASan CTest 25/25 in 1111.27 s (`ctest_asan_cbr_tuning.log`);
    GATE unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0 (`fate_cbr_tuning.log`).
- Evidence files: `build/n2_ref_probe/red_cbr_tuning_behavior.log`,
  `build/n2_ref_probe/red_cbr_tuning_l15_build.log`,
  `build/n2_ref_probe/green_cbr_tuning_cli.log`,
  `build/n2_ref_probe/probe_cbr_tuning.log`,
  `build/n2_ref_probe/probes_after_cbr_tuning.log`,
  `build/n2_ref_probe/size3_all_cbr_tuning.log`,
  `build/n2_ref_probe/size4_all_cbr_tuning.log`.

NAMED DEVIATION remaining: the zero value of the two shoot percentages means
"unset" (reference default 25), so the reference's explicit 0 percent
(zero tolerance / disable) cannot be expressed, and max_intra_bitrate_pct 0
also means the 300 default rather than the reference's "disable the intra
cap" (0). Tuning options without `--bitrate` are refused at create/CLI rather
than silently ignored. The CBR session/state deviations of P4-12h and the
codec deviations of slices 1-10 are unchanged; CRF (P4-12e) stays refused and
two-pass (P4-12f) stays deferred.


## Frame-level global motion for 8-bit 4:2:0/mono low-delay P (P4-12j) (2026-12-31)

The reference enables global motion for ENC_MR low-delay P at gm_level 2
(svt_aom_derive_gm_level / svt_aom_set_gm_controls, enc_mode_config.c:2555-2572:
CORNERS correspondence, search TRANSLATION..ROTZOOM, corners 2/4, match_sz 7,
identity exit, pp enabled). CuSV1's production low-delay P decision ran with
enableGm = 0, so GLOBALMV only ever carried the identity model. The CORNERS
estimation path was already ported and tested (P2/A3); the missing pieces were
the level-2 controls, the single-leaf preset plumbing, the CORNERS buffer
sizing and the reference-picture GM delta in the header writer.

- `src/l6_pipeline/global_me.h/.cpp`:
  - new `setGmControlsLevel2` (reference case 2 fields).
  - `estimateGlobalMotion`: the correspondence and inlier buffers are now sized
    by `num_frm_corners` for the CORNERS method (reference global_me.c:344-353,
    371); the MV methods keep the 64*b64TotalCount capacity. Before the fix
    CORNERS on a textured 128x128 frame wrote past the 64*b64TotalCount buffer
    (heap corruption / crash in the first test run).
- `src/l6_pipeline/inter_decision.h/.cpp`: `InterDecisionInput` gains
  `gmPresetWmtype` / `gmPresetWmmat[6]`; a non-zero model seeds the same state
  the in-driver estimation seeds (gmApplied/gmGlobal -> runInjection's gmMd,
  gmWmtype, icPcs, nsCtrls) before injection. GLOBALMV candidates then carry
  the global MV / wm carrier and fillClBlk records wm[0].
- `src/l8_bitstream/stream_writer.h/.cpp`: `FrameConfig` gains
  `refGmWmtype[8]` / `refGmWmmat[8][6]`; `writeFrameHeader` populates
  `pcs->ref_global_motion[1..7]`, the predictor write_global_motion uses when
  primary_ref_frame != NONE (entropy_coding.c:3064-3097). Without it the
  second P frame signalled a doubled delta on top of the reference picture's
  stored model and decoded wrong.
- `src/l19_encoder/forced_inter_driver.cpp`:
  - `LowDelayPEncoder` adds `prevSrcY` (the previous input source frame, the
    reference source GM compares against: global_me.c:137-299) and
    `prevGmWmtype` / `prevGmWmmat` (the previous frame's applied model, the
    reference picture's global_motion[LAST], pic_manager_process.c:831-833).
  - `lowDelayPEncodeMultiTile`: for 8-bit 4:2:0/mono P frames on the supported
    grid, run fast corner detection on the current source and
    `estimateGlobalMotion` over the full frame (gm_level 2 controls, current
    source vs previous source); pass the resulting field model as the preset
    to every tile's `decideInterBlock64`; write `frame.gmWmtype[1]` /
    `frame.gmWmmat[1]` and `frame.refGmWmtype[1]` / `frame.refGmWmmat[1]`;
    report `gmApplied` / `gmWmtype` / `gmWmmat` on `F1FrameDecision`. Copy the
    current source into `prevSrcY` and the applied model into `prevGm*` at the
    end of the frame.
  - The corners buffer is a heap vector: the Release CLI/test executables keep
    the default 1 MB stack (the 32 MB /STACK option is ASan-only), and a 32 KB
    stack array here overflowed the stack on the restoration P path.
- Scope (named deviation): GM is applied on the square 2x2 and 4x4 tile grids
  (128x128 and 256x256). The 64x64 no-filter single-tile path (pinned by the
  committed `structural_f1_4frame.obu` golden), 4:4:4/4:2:2, HBD, and
  non-square / non-power-of-two grids (192x128 3x2, 128x256 2x4) keep the
  identity model. The probe measured GLOBALMV prediction mismatches on some
  tiles of 192x128 (bottom-right tile) and 128x256 (second tile row); those
  grids stay byte-identical to the pre-GM streams until the mismatch is
  diagnosed. The ME-SAD level gate uses the zero-motion frame SAD as the
  total_me_sad proxy (the per-tile ME distortion is not exposed); GM therefore
  runs whenever the frame pair has motion signal.
- Tests:
  - l6 `P4-12j: gm_level 2 controls + CORNERS estimation recover a frame
    translation`: pins the level-2 control fields; a 128x128 textured frame
    shifted (-4,-2) px against its reference gives numCorrespondences > 0,
    applied = 1, wmtype TRANSLATION and a nonzero wmmat.
  - l19 `P4-12j: a preset global-motion model injects a GLOBALMV candidate at
    the global MV`: the P2-14a TRANSLATION field model yields a mode-15
    candidate at MV (-32,-16).
  - l19 `P4-12j: low-delay P 8-bit 4:2:0 estimates frame-level global motion`:
    128x128 shifted fixture through `lowDelayPEncodeFrame`: keyframe
    gmApplied 0; translated P frame gmApplied 1, gmWmtype 1 (TRANSLATION).

- RED:
  - l6 build: `test_corners_wiring.cpp(153): error C2039: 'setGmControlsLevel2':
    is not a member of 'pipeline'` (`red_gm_build.log`).
  - l19 build: `test_forced_inter_driver.cpp(3023): error C2039:
    'gmPresetWmtype': is not a member of 'pipeline::InterDecisionInput'`;
    `(3025)` `'gmPresetWmmat'`; `(3089)/(3094)` `'gmApplied'` and `(3095)`
    `'gmWmtype': is not a member of 'l19_encoder::F1FrameDecision'`
    (`red_gm_l19_build.log`).
- GREEN:
  - Focused l6 `P4-12j:*` 1 case / 18 assertions (`green_gm_l6.log`); focused
    l19 `P4-12j:*` 2 cases / 9 assertions (`green_gm_l19.log`).
  - Full l6 578/578 cases, 1,499,092 assertions (`l6_after_gm.log`); full l19
    59/59 cases, 186,655 assertions (`l19_after_gm.log`); l15 312/312, 31,611
    (`l15_after_gm.log`); full CLI 79/79 cases, 958,189 assertions
    (`cli_after_gm.log`), including the restoration low-delay P test that had
    exposed the Release stack overflow.
  - `probe_ldp_gm.py` 8 cases ALL_OK (`probe_ldp_gm.log`); old = CLI from
    `c518858` (`av1_gpu_cli_pre_gm.exe`), new = current; every new stream
    decodes with both FFmpeg/libdav1d and libaom-av1 to the encoder recon:
    - 8-bit 4:2:0 128x128 4-frame translated noise: old 7,043 -> new 6,527 B
      (changed, both decode); 256x256: 28,058 -> 25,901 B (changed, both
      decode); 128x128 mono: 7,025 -> 6,506 B (changed, both decode).
    - 128x128 static: 2,486 B unchanged; 4:4:4 128x128: 25,748 B unchanged;
      10-bit 4:2:0: 18,230 B unchanged; 192x128 translated: 10,536 B unchanged;
      128x256 translated: 14,119 B unchanged (out-of-scope grids keep identity
      GM); all decode.
  - Fixed-qp probes re-run ALL_OK (`probes_after_gm.log`).
  - Proof-matrix part 3 (936 cases, 503.9 s) and part 4 (1,392 cases,
    755.1 s) re-run on the new code in isolated `--out` directories: both
    0 failures (`size3_all_gm2.log`, `size4_all_gm2.log`).
  - Full Release CTest 25/25 in 276.40 s (`ctest_release_gm2.log`); full
    Debug ASan CTest 25/25 in 1115.11 s (`ctest_asan_gm2.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_build.log`,
  `build/n2_ref_probe/red_gm_l19_build.log`,
  `build/n2_ref_probe/green_gm_l6.log`,
  `build/n2_ref_probe/green_gm_l19.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/size3_all_gm2.log`,
  `build/n2_ref_probe/size4_all_gm2.log`.

NAMED DEVIATION remaining: frame-level GM covers the 8-bit 4:2:0/mono
low-delay P multi-tile path on the 2x2 and 4x4 square grids only; the
64x64 single-tile path stays identity (golden-pinned), 4:4:4/4:2:2 and HBD
stay identity, and non-square / non-power-of-two grids stay identity after
the measured tile-prediction mismatches on 192x128 and 128x256. The ME-SAD
level gate uses the zero-motion frame SAD proxy; only the reference source
frame (not the reference recon) is kept for GM. The CBR session/tuning and
codec deviations of slices 1-11 are unchanged; CRF (P4-12e) stays refused,
two-pass (P4-12f) deferred.


## Global-motion fix-forward: TRANSLATION-only models on the verified tile grids (P4-12k) (2026-12-31)

P4-12j wired the CORNERS frame-level GM into the 8-bit 4:2:0/mono low-delay P
multi-tile path. Verification after the commit exposed two correctness
problems and one measurement:

- Rotated 128x128 content (a ROTZOOM model recovered by the CORNERS
  estimation) decoded wrong: the new stream differed from the encoder recon on
  34,259 bytes in both decoders, while the pre-GM stream decoded. Cause: a
  nontranslational GLOBALMV MV (and the warp prediction) is derived from the
  block's frame position (aom av1/common/mv.h gm_get_motion_vector lines 275-296), but each tile decision runs on
  64x64 tile-local planes at origin (0,0); tiles away from the origin predicted
  with the wrong MV/model position.
- With TRANSLATION-only models the probe still measured GLOBALMV
  tile-prediction mismatches on 192x128 (3x2), 128x256 (2x4), 64x128 (1x2),
  320x192 (5x3) and 384x256 (6x4), while 128x128 (2x2), 256x256 (4x4), 256x128
  (4x2) and 128x64 (2x1) decode.
- A TRANSLATION GLOBALMV MV is constant over the frame (aom av1/common/mv.h gm_get_motion_vector lines 245-272), so
  the tile-local decision and the decoder agree for that model.

- `src/l19_encoder/forced_inter_driver.cpp`:
  - the per-frame GM is accepted only when `gr.field.wmtype == TRANSLATION`
    (wmtype 1); ROTZOOM/AFFINE results are rejected and the frame keeps the
    identity GM (stream byte-identical to the pre-GM encoder).
  - the GM block runs only on the verified tile grids
    `gmGridVerified = (sbCols==2&&sbRows==2)||(sbCols==4&&sbRows==4)||(sbCols==4&&sbRows==2)||(sbCols==2&&sbRows==1)`
    (128x128, 256x256, 256x128, 128x64). Other grids keep the identity model.
  - This supersedes the P4-12j scope (2x2/4x4 only): 256x128 and 128x64 now
    get translation GM, and ROTZOOM/AFFINE is explicitly excluded everywhere
    until the tile decisions carry the frame block origin.
- Test: new l19 `P4-12k: production GM accepts TRANSLATION on the verified 4x2
  grid and rejects ROTZOOM`: 256x128 translated noise -> gmApplied 1, gmWmtype
  1; 128x128 frame rotated 4 degrees -> gmApplied 0, gmWmtype 0.
- RED on `8b1cb49`: `test_forced_inter_driver.cpp(3150): CHECK( d1.gmApplied ==
  1 )` values 0 vs 1 and `(3151) CHECK( d1.gmWmtype == 1 )` 0 vs 1 (256x128 4x2
  was excluded by the P4-12j grid gate); `(3201) CHECK( d1.gmApplied == 0 )`
  values 1 vs 0 and `(3202) CHECK( d1.gmWmtype == 0 )` 2 vs 0 (ROTZOOM
  accepted) (`red_gm_fix_behavior.log`; 1 case, 11 assertions, 4 failed).
- GREEN:
  - Focused `P4-12k:*,P4-12j:*` 3 cases / 20 assertions
    (`green_gm_fix_l19.log`).
  - Full l19 60/60 cases, 186,666 assertions (`l19_after_gm_fix.log`); full l6
    578/578, 1,499,092 (`l6_after_gm_fix.log`); l15 312/312, 31,611
    (`l15_after_gm_fix.log`); CLI 79/79, 958,189 (`cli_after_gm_fix.log`).
  - `probe_ldp_gm.py` 14 cases ALL_OK (`probe_ldp_gm.log`); old = CLI from
    `c518858` (`av1_gpu_cli_pre_gm.exe`), new = current; every new stream
    decodes with both FFmpeg/libdav1d and libaom-av1 to the encoder recon:
    - changed and decode: 128x128 translated 7,043 -> 6,527 B; 256x256
      28,058 -> 25,901 B; 256x128 translated 14,005 -> 12,920 B; 128x64
      translated 3,546 -> 3,287 B; 128x128 mono translated 7,025 -> 6,506 B.
    - byte-identical old vs new and decode: rotated 128x128 10,202 B (ROTZOOM
      rejected; was the decode-broken case on 8b1cb49); static 128x128
      2,486 B; 4:4:4 25,748 B; 10-bit 4:2:0 18,230 B; translated 192x128
      10,536 B; 128x256 14,119 B; 64x128 3,617 B; 320x192 26,319 B; 384x256
      42,031 B (out-of-scope grids keep identity GM).
  - Fixed-qp probes re-run ALL_OK (`probes_after_gm_fix.log`).
  - Proof-matrix part 3 (936 cases, 514.5 s) and part 4 (1,392 cases,
    770.6 s) re-run on the new code in isolated `--out` directories: both
    0 failures (`size3_all_gm3.log`, `size4_all_gm3.log`).
  - Full Release CTest 25/25 in 280.87 s (`ctest_release_gm3.log`); full
    Debug ASan CTest 25/25 in 1121.21 s (`ctest_asan_gm3.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_fix_behavior.log`,
  `build/n2_ref_probe/green_gm_fix_l19.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/probes_after_gm_fix.log`,
  `build/n2_ref_probe/size3_all_gm3.log`,
  `build/n2_ref_probe/size4_all_gm3.log`.

NAMED DEVIATION remaining: frame-level GM applies only to TRANSLATION models
on the verified 2x2, 4x4, 4x2 and 2x1 tile grids (128x128, 256x256, 256x128,
128x64). ROTZOOM/AFFINE models, the 64x64 single-tile path, 4:4:4/4:2:2, HBD
and the other grids (192x128, 128x256, 64x128, 320x192, 384x256) keep the
identity model; the next step is to carry the tile's frame block origin into
the per-tile decision and prediction (the landmark position for
nontranslational GLOBALMV and the warp path), which should also remove the
tile-prediction mismatch on the other grids. The zero-motion SAD proxy for the
ME-SAD level gate and the slice 1-11 deviations are unchanged.


## Restoration pass-2 low-delay P re-decision honours the frame-level GM model (P4-12l) (2026-12-31)

When restoration is enabled, `lowDelayPEncodeMultiTile` runs a second pass that
re-decides and re-emits the P tiles with the restoration state (`blk2`). That
re-decision still ran `decideInterBlock64` without the frame-level GM preset,
so for frames whose header carried the TRANSLATION model the pass-2 tile
decisions were made under the identity GM and could pick a different mode than
pass 1 (measured: pass 2 chose mode 16 while pass 1 chose GLOBALMV 15).

- `src/l19_encoder/forced_inter_driver.h`: `F1FrameDecision` gains
  `pass2GmApplied` and `pass2Mode` (the pass-2 tile-0 outcome; zero when no
  restoration pass ran).
- `src/l19_encoder/forced_inter_driver.cpp`: the restoration pass-2
  re-decision sets `in.gmPresetWmtype` / `in.gmPresetWmmat` exactly like pass 1
  (the frame header already carries the model), and records the tile-0 pass-2
  outcome on `result`.
- Test: new l19 `P4-12l: restoration pass-2 low-delay P re-decision uses the
  frame-level GM model`: 128x128 translated noise with restoration on -> pass 1
  gmApplied 1, gmWmtype 1; pass2GmApplied 1; pass2Mode 15 (GLOBALMV).
- RED (pre-fix pass-2 preset removed):
  `test_forced_inter_driver.cpp(3256): CHECK( d1.pass2Mode == 15 )` values
  16 vs 15; 1 case, 7 assertions, 1 failed (`red_gm_p2_behavior.log`).
- GREEN:
  - Focused `P4-12l:*,P4-12k:*,P4-12j:*` 4 cases / 27 assertions
    (`green_gm_p2.log`).
  - Full l19 61/61 cases, 186,673 assertions (`l19_after_gm_p2.log`); full l6
    578/578, 1,499,092 (`l6_after_gm_p2.log`); l15 312/312, 31,611
    (`l15_after_gm_p2.log`); CLI 79/79, 958,189 (`cli_after_gm_p2.log`).
  - `probe_ldp_gm.py` 14 cases ALL_OK (`probe_ldp_gm.log`, unchanged expectations
    from P4-12k); new `probe_ldp_gm_rest.py` 4 cases ALL_OK
    (`probe_ldp_gm_rest.log`); old = CLI from `c518858`, new = current; every
    new stream decodes with both FFmpeg/libdav1d and libaom-av1 to the encoder
    recon:
    - restoration + translated noise: 128x128 7,205 -> 6,638 B; 256x256
      28,452 -> 26,342 B; deblock+CDEF+restoration 128x128 7,221 -> 6,656 B;
      all changed and decode.
    - static restoration 128x128: 4,660 B byte-identical and decodes.
  - Fixed-qp probes re-run ALL_OK (`probes_after_gm_p2.log`).
  - Proof-matrix part 3 (936 cases, 513.2 s) and part 4 (1,392 cases,
    767.6 s) re-run on the new code in isolated `--out` directories: both
    0 failures (`size3_all_gm4.log`, `size4_all_gm4.log`).
  - Full Release CTest 25/25 in 281.15 s (`ctest_release_gm4.log`); full
    Debug ASan CTest 25/25 in 1121.39 s (`ctest_asan_gm4.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_p2_behavior.log`,
  `build/n2_ref_probe/green_gm_p2.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/probe_ldp_gm_rest.log`,
  `build/n2_ref_probe/probes_after_gm_p2.log`,
  `build/n2_ref_probe/size3_all_gm4.log`,
  `build/n2_ref_probe/size4_all_gm4.log`.

NAMED DEVIATION remaining: extending frame-level GM to the 8-bit 4:4:4/4:2:2
searched leaf was explored in the same round and reverted: its streams changed
but both decoders rejected them, so the 4:4:4/4:2:2 and HBD low-delay P leaves
stay identity GM. The P4-12j/P4-12k scope is unchanged otherwise: TRANSLATION
models only, on the verified 2x2, 4x4, 4x2 and 2x1 tile grids (128x128,
256x256, 256x128, 128x64); ROTZOOM/AFFINE and all other grids keep identity GM;
the next step remains carrying the tile's frame block origin into the per-tile
decision and prediction. The zero-motion SAD proxy for the ME-SAD level gate
and the slice 1-11 deviations are unchanged.
## Frame-level GM for 8-bit 4:4:4/4:2:2 low-delay P and the encoder ref-MV stack global-MV default (P4-12m) (2026-12-31)

The P4-12l round explored extending frame-level GM to the 8-bit 4:4:4/4:2:2
searched leaf and reverted it because both decoders rejected the changed
streams. P4-12m diagnosed the mismatch and landed the extension on the verified
tile grids (128x128, 256x256, 256x128, 128x64).

Root cause: with a non-identity GM frame header, a per-tile 64x64 block at tile
origin has no neighbours, so the decoder fills empty nearest/near MV slots with
the global MV (aom `av1/common/mvref_common.c` `setup_ref_mv_list` lines
776-784; the reference encoder does the same in `adaptive_mv_pred.c` lines
644-646). The encoder's `gridAmvp` built its MV stack under the identity model
and the real-plane rerank could pick `NEARESTMV` with mv (0,0), which the
decoder then predicted at the global MV.

- `src/l6_pipeline/inter_grid_ctx.h` / `.cpp`: `GridAmvpInput` gains
  `gmWmtype` and `gmWmmat[6]`; `gridAmvp` seeds `gmParams[LAST_FRAME]` with the
  model so the empty stack slots take the global MV.
- `src/l6_pipeline/inter_decision.cpp`: `buildAmvp` passes the explicit
  frame-level preset (`in.gmPresetWmtype/gmPresetWmmat`) into `gridAmvp`.
  The estimated-GM 2x2 artifact grid driver keeps its pre-P4-12m stack
  behaviour (its committed `dtrace5` rows measure `refMvCount 0` and leaf 0
  `NEARESTMV` mv 0).
- `src/l19_encoder/forced_inter_driver.cpp`: the GM block runs for the 8-bit
  4:4:4/4:2:2 leaf on the verified grids; the 4:4:4/4:2:2 proxy decision sets
  the TRANSLATION preset; `F1FrameDecision` reports `gmApplied/gmWmtype/
  gmWmmat` for 4:4:4/4:2:2 too.
- Tests: new l6 `P4-12m: gridAmvp fills empty LAST MV slots with the global
  MV`; new l19 `P4-12m: 8-bit 4:4:4/4:2:2 low-delay P carries frame-level GM
  at the global MV`. P4-12l's `pass2Mode` assertion now accepts 15 or 13
  (re-captured RED false with the pass-2 preset removed).
- RED: l6 compile error C2039 `gmWmtype` is not a member of `GridAmvpInput`;
  l19 behavioral `CHECK( d1.gmApplied == 1 )` 0 vs 1, `CHECK( d1.gmWmtype == 1 )`
  0 vs 1, mode not 15/13 (16 assertions, 8 failed).
- GREEN:
  - Focused l6 1 case / 6 assertions; l19 `P4-12l:*,P4-12m:*` 2 cases /
    23 assertions.
  - Full l6 579/579, 1,499,098; l19 62/62, 186,689; l15 312/312, 31,611;
    CLI 79/79, 958,189.
  - `probe_ldp_gm_444.py` 16 cases ALL_OK: translated 4:4:4 128x128
    85,526 -> 31,632 B, 256x256 364,474 -> 126,357 B, 256x128 163,796 ->
    63,289 B, 128x64 27,814 -> 15,860 B, restoration 85,420 -> 31,692 B;
    translated 4:2:2 128x128 55,925 -> 21,355 B, 256x256 236,747 -> 85,296 B,
    256x128 106,805 -> 42,810 B, 128x64 18,080 -> 10,741 B, restoration
    55,958 -> 21,403 B; static, rotated and 192x128 unchanged and decode; all
    16 new streams decode with both FFmpeg/libdav1d and libaom-av1 to the
    encoder recon.
  - `probe_ldp_gm.py` 14 cases ALL_OK (the 4:4:4 case is now changed:
    25,748 -> 11,035 B); `probe_ldp_gm_rest.py` 4 cases ALL_OK (restoration
    128x128 7,205 -> 6,635 B, 256x256 28,452 -> 26,329 B, deblock+CDEF+
    restoration 7,221 -> 6,655 B, static 4,660 B unchanged and decodes).
  - Fixed-qp probes re-run ALL_OK (`probes_after_gm_mv.log`).
  - Proof-matrix part 3 (936 cases, 512.6 s) and part 4 (1,392 cases,
    767.7 s) re-run in isolated `--out` directories: 0 failures
    (`size3_all_gm5.log`, `size4_all_gm5.log`).
  - Full Release CTest 25/25 in 281.61 s (`ctest_release_gm5.log`); full
    Debug ASan CTest 25/25 in 1123.53 s (`ctest_asan_gm5.log`); GATE
    unchanged (920,796 B / 442 lines, SHA-256
    6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C);
    FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_mv_stack_compile.log`,
  `build/n2_ref_probe/red_gm_444_behavior.log`,
  `build/n2_ref_probe/green_gm_mv_stack_l6.log`,
  `build/n2_ref_probe/green_gm_p2_p4_12m.log`,
  `build/n2_ref_probe/l6_after_gm_mv2.log`,
  `build/n2_ref_probe/l19_after_gm_mv2.log`,
  `build/n2_ref_probe/probe_ldp_gm_444.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/probe_ldp_gm_rest.log`,
  `build/n2_ref_probe/probes_after_gm_mv.log`,
  `build/n2_ref_probe/size3_all_gm5.log`,
  `build/n2_ref_probe/size4_all_gm5.log`,
  `build/n2_ref_probe/ctest_release_gm5.log`,
  `build/n2_ref_probe/ctest_asan_gm5.log`.
## Frame-level GM for HBD low-delay P on the verified tile grids (P4-12n) (2026-12-31)

The HBD (10/12-bit) low-delay P path now carries the same frame-level
TRANSLATION GM model as the 8-bit path on the verified tile grids (128x128,
256x256, 256x128, 128x64) for 4:2:0/mono and 4:4:4/4:2:2.

- `src/l19_encoder/forced_inter_driver.cpp` `lowDelayPEncodeFrame10`:
  - builds an 8-bit downshifted full-frame source plane (bitDepth - 8 shift)
    and estimates GM once per P frame from the current vs previous downshifted
    source (CORNERS, `setGmControlsLevel2`, zero-motion frame SAD proxy,
    TRANSLATION only on the verified grids);
  - presets `gmPresetWmtype/gmPresetWmmat` into both 8-bit downshifted proxy
    decisions (4:4:4/4:2:2 and 4:2:0/mono), so the HBD re-rank's trace carries
    the global MV (the preset ref-MV stack fill from P4-12m);
  - writes the HBD frame header GM fields (`gmWmtype[1]/gmWmmat[1]` and the
    `refGmWmtype[1]/refGmWmmat[1]` delta chain);
  - reports `gmApplied/gmWmtype/gmWmmat` on `F1FrameDecision` (both the proxy
    result block and the post-re-rank block);
  - stores the downshifted source in `enc->prevSrcY` and the applied model in
    `enc->prevGmWmtype/Wmmat` at end of frame.
- Test: new l19 `P4-12n: HBD low-delay P carries frame-level GM at the global
  MV` (128x128 translated noise, 10-bit and 12-bit 4:2:0, 10-bit 4:4:4 and
  10-bit 4:2:2; gmApplied 1, gmWmtype 1, mode 15 or 13, mv 32,16).
- RED on `4ee810d`: `CHECK( d1.gmApplied == 1 )` 0 vs 1 and
  `CHECK( d1.gmWmtype == 1 )` 0 vs 1 for all four configurations, mode not
  15/13, `CHECK( d1.mvX == 32 )` 30 vs 32, `CHECK( d1.mvY == 16 )` 16/18 vs 16;
  1 case, 32 assertions, 16 failed.
- GREEN:
  - Focused l19 P4-12n 1 case / 32 assertions.
  - Full l19 63/63, 186,721; l6 579/579, 1,499,098; l15 312/312, 31,611;
    CLI 79/79, 958,189.
  - `probe_ldp_gm_hbd.py` 23 cases ALL_OK: 10-bit 4:2:0 128x128
    43,720 -> 16,341 B, 256x256 175,897 -> 65,153 B, 256x128 84,264 ->
    32,635 B, 128x64 20,082 -> 8,200 B, restoration 43,817 -> 16,394 B;
    12-bit 4:2:0 43,907 -> 16,313 B, restoration 43,979 -> 16,382 B;
    10-bit mono 28,167 -> 11,079 B; 10-bit 4:4:4 92,719 -> 31,752 B,
    256x128 179,171 -> 63,575 B, restoration 92,838 -> 31,843 B; 10-bit
    4:2:2 60,030 -> 21,489 B, 256x128 116,428 -> 42,956 B, restoration
    60,138 -> 21,556 B; static, rotated and 192x128 unchanged and decode; every
    new stream decodes with both FFmpeg/libdav1d and libaom-av1 to the encoder
    recon.
  - `probe_ldp_gm.py` 14 cases ALL_OK (10-bit 4:2:0 case now changed:
    18,230 -> 8,195 B); `probe_ldp_gm_444.py` 16 cases ALL_OK;
    `probe_ldp_gm_rest.py` 4 cases ALL_OK; fixed-qp probes ALL_OK.
  - Proof-matrix part 3 (936 cases, 513.3 s) and part 4 (1,392 cases,
    767.8 s) re-run in isolated output dirs: 0 failures.
  - Full Release CTest 25/25 in 282.00 s; full Debug ASan CTest 25/25 in
    1127.85 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_hbd_behavior.log`,
  `build/n2_ref_probe/green_gm_hbd_l19.log`,
  `build/n2_ref_probe/l19_after_gm_hbd.log`,
  `build/n2_ref_probe/l6_after_gm_hbd.log`,
  `build/n2_ref_probe/l15_after_gm_hbd.log`,
  `build/n2_ref_probe/cli_after_gm_hbd.log`,
  `build/n2_ref_probe/probe_ldp_gm_hbd.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/probe_ldp_gm_444.log`,
  `build/n2_ref_probe/probe_ldp_gm_rest.log`,
  `build/n2_ref_probe/probes_after_gm_hbd.log`,
  `build/n2_ref_probe/size3_all_gm6.log`,
  `build/n2_ref_probe/size4_all_gm6.log`,
  `build/n2_ref_probe/ctest_release_gm6.log`,
  `build/n2_ref_probe/ctest_asan_gm6.log`.
## TRANSLATION GM on every low-delay P tile grid (P4-12o) (2026-12-31)

The P4-12k grid restriction is removed: with the P4-12m ref-MV stack fill in
place, the earlier out-of-scope grid mismatches (192x128 3x2, 128x256 2x4,
64x128 1x2, 320x192 5x3, 384x256 6x4) were the same NEARESTMV-vs-global-MV
default bug, not a tile-position problem. Every 64x64 tile grid is now eligible
for the frame-level TRANSLATION model in both `lowDelayPEncodeMultiTile`
(8-bit) and `lowDelayPEncodeFrame10` (HBD). ROTZOOM/AFFINE still keep the
identity model because they need the frame block origin and a full-frame warp
window.

- `src/l19_encoder/forced_inter_driver.cpp`: the `gmGridVerified` condition is
  removed from the 8-bit GM block, the HBD GM block and the HBD `prevSrcY`
  update.
- Test: new l19 `P4-12o: translation GM on non-power-of-two tile grids
  (192x128, 3x2)` (8-bit 4:2:0, 10-bit 4:2:0 and 8-bit 4:4:4 translated noise:
  gmApplied 1, gmWmtype 1, mode 15 or 13, mv 32,16).
- RED on `a0b701a`: `CHECK( d1.gmApplied == 1 )` 0 vs 1,
  `CHECK( d1.gmWmtype == 1 )` 0 vs 1, mode not 15/13,
  `CHECK( d1.mvY == 16 )` 18 vs 16 (kind 0) and 14 vs 16 (kinds 1 and 2);
  1 case, 24 assertions, 12 failed.
- GREEN:
  - Focused `P4-12o:*,P4-12n:*,P4-12m:*,P4-12l:*,P4-12k:*,P4-12j:*` 7 cases /
    99 assertions; full l19 64/64, 186,745; l6 579/579, 1,499,098; l15
    312/312, 31,611; CLI 79/79, 958,189.
  - `probe_ldp_gm.py` 14 cases ALL_OK: 8-bit 4:2:0 192x128 10,536 -> 9,792 B,
    128x256 14,119 -> 13,091 B, 64x128 3,617 -> 3,376 B, 320x192 26,319 ->
    24,284 B, 384x256 42,031 -> 38,924 B; verified-grid values 128x128
    7,043 -> 6,524 B, 256x256 28,058 -> 25,886 B, 256x128 14,005 -> 12,916 B,
    128x64 3,546 -> 3,286 B, mono 7,025 -> 6,503 B, 4:4:4 25,748 -> 11,035 B,
    10-bit 4:2:0 18,230 -> 8,195 B; static 2,486 B and rotated 10,202 B
    unchanged and decode.
  - `probe_ldp_gm_444.py` 22 cases ALL_OK: 4:4:4 192x128 142,773 -> 47,416 B,
    128x256 170,361 -> 63,183 B, 64x128 35,010 -> 15,863 B, restoration
    192x128 142,864 -> 47,496 B; 4:2:2 192x128 92,649 -> 32,005 B, 128x256
    108,798 -> 42,689 B, 64x128 22,536 -> 10,761 B, restoration 192x128
    92,747 -> 32,079 B.
  - `probe_ldp_gm_hbd.py` 30 cases ALL_OK: 10-bit 4:2:0 192x128 67,609 ->
    24,440 B, 128x256 80,182 -> 32,536 B, 64x128 16,294 -> 8,204 B, restoration
    192x128 67,721 -> 24,522 B; 10-bit 4:4:4 192x128 143,430 -> 47,681 B,
    128x256 171,314 -> 63,462 B, restoration 192x128 143,552 -> 47,799 B;
    10-bit 4:2:2 192x128 93,052 -> 32,210 B, 128x256 110,408 -> 42,902 B,
    restoration 192x128 93,203 -> 32,313 B.
  - `probe_ldp_gm_rest.py` 5 cases ALL_OK (restoration 4:2:0 192x128
    10,709 -> 9,963 B); fixed-qp probes ALL_OK.
  - Proof-matrix part 3 (936 cases, 507.5 s) and part 4 (1,392 cases,
    758.8 s) re-run in isolated output dirs: 0 failures.
  - Full Release CTest 25/25 in 282.00 s; full Debug ASan CTest 25/25 in
    1131.93 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_allgrid_behavior.log`,
  `build/n2_ref_probe/green_gm_allgrid_l19.log`,
  `build/n2_ref_probe/l19_after_gm_allgrid.log`,
  `build/n2_ref_probe/l6_after_gm_allgrid.log`,
  `build/n2_ref_probe/l15_after_gm_allgrid.log`,
  `build/n2_ref_probe/cli_after_gm_allgrid.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/probe_ldp_gm_444.log`,
  `build/n2_ref_probe/probe_ldp_gm_hbd.log`,
  `build/n2_ref_probe/probe_ldp_gm_rest.log`,
  `build/n2_ref_probe/probes_after_gm_allgrid.log`,
  `build/n2_ref_probe/size3_all_gm7.log`,
  `build/n2_ref_probe/size4_all_gm7.log`,
  `build/n2_ref_probe/ctest_release_gm7.log`,
  `build/n2_ref_probe/ctest_asan_gm7.log`.


## ROTZOOM global motion on 8-bit 4:2:0/mono low-delay P (P4-12p) (2026-12-31)

The gm_level 2 estimator (CORNERS, TRANSLATION..ROTZOOM) recovers a ROTZOOM
model on rotated content; P4-12k rejected it because the per-tile decisions
ran on tile-local planes at origin (0,0). P4-12p carries it on the 8-bit
4:2:0/mono multi-tile path.

- `src/l19_encoder/forced_inter_driver.cpp`: accepts `wmtype 2` when the
  warped footprint of every 64x64 tile (`[px-8, px+78]` mapped through the
  affine model) stays 16 px inside the tile's 128-px padded reference window
  in every non-frame-edge direction (`ldpGmRotzoomFits`); quantizes the model
  to the header's transmitted precision (translation >> 10, alpha >> 1) and
  checks the signed subexp bounds. Each tile decision gets a TRANSLATION
  preset at the tile-centre global MV (`ldpGmRotzoomTileMv`: block centre
  `mi*4 + 32 - 1`, `gm_get_motion_vector_enc` formula); every leaf is emitted
  as GLOBALMV with the frame ROTZOOM model expressed in the tile window's
  coordinates (`ldpGmRotzoomWindowModel`, window origin `(px-128, py-128)`).
  The restoration pass-2 re-decision and emission use the same window.
- `src/l6_pipeline/pipeline.h` / `pipeline.cpp`: `encodeFrameInterQ` gained a
  trailing `gmBorder` (default 0, so every earlier caller is byte-identical).
  With `gmBorder = 128` the prediction carrier's reference pointers sit at the
  window base, the block origin/frame dims are `(128, 128)` / 320x320, and the
  destination origin is overridden to `(0, 0)` (`dst_origin_x/y/set` on
  `InterPredictionArgs` and `InterCodingLoopCarrier`) so the prediction still
  lands at the tile origin while the recon planes keep their own 8-px padding;
  `blk.wm[0]` drives the l17 warp and translational blocks read the same
  pixels. `src/l19_encoder/inter_prediction_adapter.cpp` uses the destination
  origin for the recon write and keeps `blk_org_x/y` as the reference origin in
  the warp arm and the generic luma/chroma arms.
- Debug ASan finding fixed in the same slice: the first emission form formed
  `&reconY.at(-128, -128)` on the 8-px-padded tile recon plane (invalid vector
  subscript in the Debug STL build; ASan l19 aborted with 0xc0000409). The
  destination-origin override above replaced it; no out-of-bounds recon pointer
  is formed.
- Header reference model: the frame-header GM delta is written against the
  decoder's `ref_global_motion[LAST]`; for a keyframe reference that is the
  identity model with matrix `{0, 0, 1<<16, 0, 0, 1<<16}`, which the driver
  now spells out instead of zeros (zeros desynced the ROTZOOM header; both
  decoders rejected the stream until fixed).
- Test: new l19 `P4-12p: 8-bit low-delay P carries a frame-level ROTZOOM
  model` (128x128 rotated 4 deg: gmApplied 1, gmWmtype 2, mode 15 GLOBALMV);
  P4-12k's rotated block now expects the ROTZOOM acceptance.
- RED on `ae9db9f`: `CHECK( d1.gmApplied == 1 )` 0 vs 1, `CHECK( d1.gmWmtype
  == 2 )` 0 vs 2, mode not 15 for 8-bit 4:2:0; 1 case, 7 assertions, 3 failed
  (red_gm_rot_behavior.log).
- GREEN: focused P4-12p..P4-12j 8 cases / 107 assertions
  (green_gm_rot_l19.log); full l19 65/65, 186,753; l6 579/579, 1,499,098; l15
  312/312, 31,611; CLI 79/79, 958,189.
- `probe_ldp_gm.py` 22 cases ALL_OK: rotated 128x128 10,202 -> 10,526 B,
  192x128 15,306 -> 15,828 B, 128x256 20,453 -> 21,256 B, 256x256 40,748 ->
  43,036 B, 128x64 5,104 -> 5,320 B, mono 10,178 -> 10,497 B, textured chroma
  18,015 -> 18,657 B, restoration 10,260 -> 9,852 B; rotated static 2,970 B
  unchanged; translated values unchanged; every new stream decodes with both
  FFmpeg/libdav1d and libaom-av1 to the encoder recon.
- `probe_ldp_gm_444.py` 22 cases ALL_OK; `probe_ldp_gm_hbd.py` 30 cases
  ALL_OK; `probe_ldp_gm_rest.py` 5 cases ALL_OK; 16 legacy fixed-qp/HBD
  probes ALL_OK.
- Proof-matrix part 3 (936 cases, 514.3 s) and part 4 (1,392 cases,
  771.1 s) re-run in isolated output dirs: 0 failures.
- Full Release CTest 25/25 in 282.90 s; full Debug ASan CTest 25/25 in
  1133.66 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_rot_behavior.log`,
  `build/n2_ref_probe/green_gm_rot_l19.log`,
  `build/n2_ref_probe/l19_after_gm_rot.log`,
  `build/n2_ref_probe/l6_after_gm_rot.log`,
  `build/n2_ref_probe/l15_after_gm_rot.log`,
  `build/n2_ref_probe/cli_after_gm_rot.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/probe_ldp_gm_444.log`,
  `build/n2_ref_probe/probe_ldp_gm_hbd.log`,
  `build/n2_ref_probe/probe_ldp_gm_rest.log`,
  `build/n2_ref_probe/probes_after_gm_rot.log`,
  `build/n2_ref_probe/size3_all_gm9.log`,
  `build/n2_ref_probe/size4_all_gm9.log`,
  `build/n2_ref_probe/ctest_release_gm9.log`,
  `build/n2_ref_probe/ctest_asan_gm9.log`.


## ROTZOOM global motion on 8-bit 4:4:4/4:2:2 low-delay P (P4-12q) (2026-12-31)

The 8-bit 4:4:4/4:2:2 low-delay P leaf now accepts the frame-level ROTZOOM
model. The 4:2:0 proxy decision keeps the TRANSLATION preset at the tile-centre
global MV and the leaf is emitted as GLOBALMV with the frame model in the tile
window's coordinates.

- `src/l19_encoder/forced_inter_driver.cpp`: the 4:4:4/4:2:2 branch accepts
  `gmBorder > 0` (the same `ldpGmRotzoomFits` acceptance as 4:2:0/mono); the
  proxy decision receives `ldpGmRotzoomPreset`, and on ROTZOOM frames the
  real-plane re-rank is skipped: the proxy's normalized skip=0 / tx_depth=0
  are emitted, the mode is forced to GLOBALMV at the tile-centre MV and
  `blk.wm[0]` carries the window model. Pass-1 and restoration pass-2 emission
  pass `gmBorder` to `encodeFrameInterZeroMvChromaQ`.
- `src/l6_pipeline/gm_warp_window.h/.cpp`: new `predictGmWarpWindowQ8`
  (8-bit 4:4:4/4:2:2 ROTZOOM warp on Y/U/V through l17 `av1WarpPlane` with the
  window base pointers, the window model and the real subsampling: 4:4:4
  borders 128/128 with 320x320 frames, 4:2:2 borders 64/128 with 160x320 chroma
  frames). `encodeFrameInterZeroMvChromaQ` uses it when `gmBorder > 0`
  (the adapter's warp arm is 4:2:0-only). The helper lives in its own
  translation unit because `warped_motion.h` pulls l12 `convolve.h`, whose
  `SWITCHABLE_FILTERS` enumerator collides with rate_est.h's macro when included
  after pipeline.h.
- Release stack finding fixed in the same slice: adding the ROTZOOM locals
  tipped `lowDelayPEncodeMultiTile` over the Release 1 MB stack. The two large
  `entropy::EcFrameContext` snapshots (`frameBase` and the per-tile `fcTile`)
  in both `lowDelayPEncodeMultiTile` and `lowDelayPEncodeFrame10` now live in
  one-element heap vectors; the emitted bits are unchanged (the 4:2:0 and HBD
  probes are byte-identical).
- Test: new l19 `P4-12q: 8-bit 4:4:4/4:2:2 low-delay P carries a frame-level
  ROTZOOM model` (128x128 rotated 4 deg, textured chroma, 4:4:4 and 4:2:2:
  gmApplied 1, gmWmtype 2, mode 15 GLOBALMV).
- RED on `a20d41e`: for both kinds `CHECK( d1.gmApplied == 1 )` 0 vs 1,
  `CHECK( d1.gmWmtype == 2 )` 0 vs 2 and `CHECK( d1.mode == 15 )` 16 vs 15;
  1 case, 14 assertions, 6 failed (red_gm_rot444_behavior.log).
- GREEN: full l19 66/66, 186,767; l6 579/579, 1,499,098; l15 312/312, 31,611;
  CLI 79/79, 958,189.
- `probe_ldp_gm_444.py` 30 cases ALL_OK (new rotated cases; old identity GM ->
  ROTZOOM, both FFmpeg/libdav1d and libaom-av1 decode to encoder recon):
  - 4:4:4: 128x128 31,299 -> 8,007 B; 192x128 46,906 -> 11,973 B; 128x256
    62,722 -> 15,915 B; restoration 31,352 -> 8,075 B; rotated static 10,787 B
    unchanged.
  - 4:2:2: 128x128 31,297 -> 8,006 B; 192x128 46,903 -> 11,971 B; 128x256
    62,719 -> 15,912 B; restoration 31,350 -> 8,073 B; rotated static 10,784 B
    unchanged.
  - Translated 4:4:4/4:2:2 values unchanged.
- `probe_ldp_gm.py` 22 cases ALL_OK; `probe_ldp_gm_rest.py` 5 cases ALL_OK;
  `probe_ldp_gm_hbd.py` 30 cases ALL_OK; 16 legacy fixed-qp/HBD probes ALL_OK.
- Proof-matrix part 3 (936 cases, 503.3 s) and part 4 (1,392 cases,
  753.7 s) re-run in isolated output dirs: 0 failures.
- Full Release CTest 25/25 in 281.73 s; full Debug ASan CTest 25/25 in
  1128.65 s; GATE unchanged; FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_rot444_behavior.log`,
  `build/n2_ref_probe/green_gm_rot444_l19.log`,
  `build/n2_ref_probe/l19_after_gm_rotq.log`,
  `build/n2_ref_probe/l6_after_gm_rotq.log`,
  `build/n2_ref_probe/l15_after_gm_rotq.log`,
  `build/n2_ref_probe/cli_after_gm_rotq.log`,
  `build/n2_ref_probe/probe_ldp_gm.log`,
  `build/n2_ref_probe/probe_ldp_gm_444.log`,
  `build/n2_ref_probe/probe_ldp_gm_hbd.log`,
  `build/n2_ref_probe/probe_ldp_gm_rest.log`,
  `build/n2_ref_probe/probes_after_gm_rotq.log`,
  `build/n2_ref_probe/size3_all_gm10.log`,
  `build/n2_ref_probe/size4_all_gm10.log`,
  `build/n2_ref_probe/ctest_release_gm10.log`,
  `build/n2_ref_probe/ctest_asan_gm10.log`.

## HBD ROTZOOM global motion on the 10/12-bit low-delay P leaf (P4-12r) (2026-12-31)

The 10/12-bit low-delay P multi-tile path (4:2:0, mono, 4:4:4 and 4:2:2) now accepts the frame-level ROTZOOM model and emits GLOBALMV through a native 16-bit windowed warp on the real HBD planes. The 8-bit-downshifted proxy decision keeps the TRANSLATION preset at the tile-centre global MV; every leaf is GLOBALMV at that MV with the frame model in tile-window coordinates; the HBD real-plane candidate re-rank is skipped on ROTZOOM frames (skip=0, tx_depth=0 emitted) and restoration pass-2 re-emits the same decision with gmBorder.

- `src/l19_encoder/forced_inter_driver.cpp`: HBD GM acceptance (wmtype 2 with ldpGmRotzoomFits, ROTZOOM convention pinned, header-precision quantization and signed subexp bounds, gmBorder = kF1Border = 128); both HBD branches (4:4:4/4:2:2 and 4:2:0/mono) use the tile-centre translation preset, force mode 15 GLOBALMV + window model after the proxy decision, skip the HBD re-rank on ROTZOOM frames, and pass gmBorder to pass-1 and restoration pass-2 emission.
- `src/l17_inter/warped_motion.h/.cpp`: new `highbdWarpPlane16` (static `highbdWarpAffine16C`), a native uint16 twin of `highbdWarpPlane` with the same integer arithmetic, ROTZOOM expansion and shear terms (named deviation: the reference highbd warp reads packed 8-bit + 2-bit reference planes limited to 10-bit samples; the twin reads uint16 directly so 12-bit planes share the path).
- `src/l6_pipeline/gm_warp_window.h/.cpp`: new `pipeline::predictGmWarpWindowHbd`, the HBD twin of `predictGmWarpWindowQ8` (window base pointers from tile-origin uint16 refs, 320x320 luma window, chroma 160x160 / 320x320 / 160x320 for 4:2:0 / 4:4:4 / 4:2:2, block origin gmBorder, recon at tile origin, monochrome skips U/V).
- `src/l6_pipeline/pipeline.h/.cpp`: `encodeFrameInterZeroMvChromaHbd10Q` and `encodeFrameInterHbd10Q` gained trailing gmBorder (default 0); the 4:4:4/4:2:2 HBD leaf and the 4:2:0/mono HBD leaf (via `encodeHbd10InterLeaf`) call `predictGmWarpWindowHbd` when gmBorder > 0, wm[0].wmtype > 1 and mode is GLOBALMV; the existing adapter path is used otherwise.
- `src/l6_pipeline/inter_rate_bridge.cpp`: `buildDefaultInterRateTables` zeroes the heap InterRateTables in place (`std::memset(out, 0, sizeof(*out))`) instead of materializing an ~850 KB temporary via `*out = InterRateTables{}` (measured stack frame 849,728 B -> below 2 KB); the HBD re-rank chain otherwise tripped the Release 1 MB stack once the driver frame grew. Emitted bits are unchanged.
- Tests: l19 `P4-12r: HBD low-delay P carries a frame-level ROTZOOM model` (5 configs) and l17 `P4-12r: highbdWarpPlane16 matches the packed highbdWarpPlane on 10-bit planes` (packed 8+2-bit reference warp as exact oracle; translation + two ROTZOOM models; luma and chroma; cropped block; 12 assertions).
- RED on `9bd58a4`: l19 P4-12r 1 case, 35 assertions, 15 failed (for each config gmApplied 0 vs 1, gmWmtype 0 vs 2, mode 16 vs 15; red_gm_rot_hbd_behavior.log).
- GREEN: l19 P4-12r 35/35 and P4-12r+P4-12n 67/67; l17 twin 12/12; full l17 205/205, 167,885; l19 67/67, 186,802; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189.
- `probe_ldp_gm_hbd.py` 42 cases ALL_OK (original 30 plus 12 rotated cases; rotated frames now carry textured chroma; both FFmpeg/libdav1d and libaom-av1 decode to encoder recon): 10-bit 4:2:0 50,620 -> 25,169 B; 12-bit 4:2:0 50,611 -> 25,168 B; 10-bit 4:2:0 restoration 50,696 -> 25,258 B; 12-bit 4:2:0 restoration 50,678 -> 25,247 B; mono 10-bit 31,392 -> 8,019 B; 4:4:4 108,461 -> 76,228 B; 4:2:2 70,233 -> 47,531 B; 4:4:4 restoration 108,580 -> 76,355 B; 4:2:2 restoration 70,326 -> 47,635 B; 4:4:4 3x2 grid 162,651 -> 114,140 B; 4:2:2 2x4 grid 140,836 -> 95,000 B; rotated static 4:2:0 15,752 B and 4:4:4 30,209 B unchanged; translated values unchanged.
- `probe_ldp_gm.py` 22 cases ALL_OK; `probe_ldp_gm_rest.py` 5 cases ALL_OK; `probe_ldp_gm_444.py` 30 cases ALL_OK; 16 legacy fixed-qp/HBD probes ALL_OK.
- Proof-matrix part 3 (936 cases, 512.7 s) and part 4 (1,392 cases, 768.0 s) re-run in isolated output dirs: 0 failures.
- Full Release CTest 25/25 in 282.02 s; full Debug ASan CTest 25/25 in 1133.55 s; byte-safe GATE unchanged (920,796 B / 442 lines); FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_rot_hbd_behavior.log`, `build/n2_ref_probe/green_gm_rot_hbd_l19.log`, `build/n2_ref_probe/green_gm_rot_hbd_l17.log`, `build/n2_ref_probe/l17_after_gm_rot_hbd.log`, `build/n2_ref_probe/l19_after_gm_rot_hbd.log`, `build/n2_ref_probe/l6_after_gm_rot_hbd.log`, `build/n2_ref_probe/l15_after_gm_rot_hbd.log`, `build/n2_ref_probe/cli_after_gm_rot_hbd.log`, `build/n2_ref_probe/probe_ldp_gm.log`, `build/n2_ref_probe/probe_ldp_gm_444.log`, `build/n2_ref_probe/probe_ldp_gm_hbd.log`, `build/n2_ref_probe/probe_ldp_gm_rest.log`, `build/n2_ref_probe/probes_after_gm_rot_hbd.log`, `build/n2_ref_probe/size3_all_gm11.log`, `build/n2_ref_probe/size4_all_gm11.log`, `build/n2_ref_probe/ctest_release_gm11.log`, `build/n2_ref_probe/ctest_asan_gm11.log`.

## ROTZOOM leaves run the real-plane skip/TX-depth decision (P4-12s) (2026-12-31)

ROTZOOM leaves on the 8-bit 4:4:4/4:2:2 and HBD low-delay P paths now decide skip and luma TX depth on the real planes through the windowed warp, like translation frames. P4-12q/P4-12r emitted the proxy's normalized skip=0/tx_depth=0 because the real-plane candidate re-rank was skipped on ROTZOOM frames; the re-rank now scores the single eligible GLOBALMV candidate with the windowed-warp prediction.

- `src/l6_pipeline/gm_warp_window.h/.cpp`: new `predictGmWarpWindowQ8Raw` (raw-pointer form of the 8-bit windowed warp; `predictGmWarpWindowQ8` forwards to it); the HBD re-rank uses `predictGmWarpWindowHbd`.
- `src/l6_pipeline/inter_decision.h`: `InterRerankInput` and `InterHbdRerankInput` gained `gmBorder`, `gmWmtype`, `gmWmmat[6]`.
- `src/l6_pipeline/inter_decision.cpp`: `evaluateCandidate8` and `evaluateHbdCandidate`: with `gmBorder > 0` only the GLOBALMV single-reference candidate (`mode 15`, `refFrame[0] == LAST`, no compound/motion-mode) is eligible and its prediction is the windowed warp on the real planes; otherwise the adapter path is unchanged. The lossy/lossless scoring loops (skip option, luma TX depth 0/1, WHT bits, fullCost rate arms) are unchanged and now run on the warped prediction.
- `src/l19_encoder/forced_inter_driver.cpp`: the three ROTZOOM re-rank sites (8-bit 4:4:4/4:2:2 pass-1, HBD 4:4:4/4:2:2, HBD 4:2:0/mono) no longer skip the real-plane re-rank: they pass `gmBorder`/`gmWmtype = ROTZOOM`/`gmWmmat = ldpGmRotzoomWindowModel(...)`; after the winner is copied the leaf is kept GLOBALMV at the tile-centre MV with the window model while `skip`/`tx_depth` come from the real-plane scan; without a GLOBALMV candidate the previous forced skip=0/tx_depth=0 fallback remains; restoration pass-2 re-emits `tileDecisions` with the chosen skip/tx and the same windowed warp.
- Tests: new l19 `P4-12s: ROTZOOM leaves decide skip on the real planes` (8-bit 4:4:4, 8-bit 4:2:2, 10-bit 4:2:0, 10-bit 4:4:4, 10-bit 4:2:2; qindex 255; expects gmApplied 1, gmWmtype 2, mode 15, skip 1) and two oracle tests `P4-12s: HBD ROTZOOM re-rank predicts the GLOBALMV leaf with the windowed warp` / `P4-12s: 8-bit ROTZOOM re-rank predicts the GLOBALMV leaf with the windowed warp` (source built by the windowed warp itself; expects evaluated 1, SSE 0, skip 1, tx_depth 0).
- RED on `1d1d517`: behavioral test 1 case, 40 assertions, 5 failed (`d1.skip == 1`: 0 vs 1 for all five configs; captured before the 8-bit test lambda was switched to the qindex-derived value - the old code forces skip=0 regardless); oracle tests compile RED C2039 (`gmBorder`/`gmWmtype`/`gmWmmat` not members).
- GREEN: P4-12s 3 cases, 58 assertions; full l19 70/70, 186,860; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,189.
- `probe_ldp_gm_444.py` 30 cases ALL_OK (both FFmpeg/libdav1d and libaom-av1 decode to encoder recon): rotated 8-bit 4:4:4 128x128 31,299 -> 28,421 B; 192x128 46,906 -> 42,503 B; 128x256 62,722 -> 56,506 B; restoration 31,352 -> 28,474 B; 8-bit 4:2:2 31,297 -> 28,420 B; 46,903 -> 42,501 B; 62,719 -> 56,503 B; restoration 31,350 -> 28,472 B; rotated static 4:4:4 10,787 B and 4:2:2 10,784 B unchanged. (The forced P4-12q output was 8,007/8,006 B because the skipped real-plane search suppressed the TX-depth/skip options; the ROTZOOM leaf now makes the same real-plane decision as the 4:2:0 path, so the stream is about 9% smaller than the identity-GM baseline instead of about 74% smaller at forced TX depth 0.)
- `probe_ldp_gm_hbd.py` 42 cases ALL_OK: rotated 10-bit 4:2:0 50,620 -> 45,662 B; 12-bit 4:2:0 50,611 -> 45,658 B; 10-bit 4:2:0 restoration 50,696 -> 45,732 B; 12-bit 4:2:0 restoration 50,678 -> 45,711 B; mono 10-bit 31,392 -> 28,514 B; 4:4:4 108,461 -> 96,726 B; 4:2:2 70,233 -> 68,030 B; 4:4:4 restoration 108,580 -> 96,830 B; 4:2:2 restoration 70,326 -> 68,112 B; 4:4:4 3x2 grid 162,651 -> 144,804 B; 4:2:2 2x4 grid 140,836 -> 135,741 B; rotated static 4:2:0 15,752 B and 4:4:4 30,209 B unchanged; translated values unchanged.
- `probe_ldp_gm.py` 22 cases ALL_OK (rotated 8-bit 4:2:0/mono values unchanged - that path already decided on the real planes); `probe_ldp_gm_rest.py` 5 cases ALL_OK; 16 legacy fixed-qp/HBD probes ALL_OK.
- Proof-matrix part 3 (936 cases, 501.0 s) and part 4 (1,392 cases, 748.0 s) re-run in isolated output dirs: 0 failures.
- Full Release CTest 25/25 in 283.17 s; full Debug ASan CTest 25/25 in 1117.64 s; byte-safe GATE unchanged (920,796 B / 442 lines); FATE PASS 32 / FAIL 0.
- Evidence files: `build/n2_ref_probe/red_gm_rot_skip_behavior.log`, `build/n2_ref_probe/red_gm_rot_skip_oracle_build.log`, `build/n2_ref_probe/green_gm_rot_skip_l19.log`, `build/n2_ref_probe/l19_after_gm_rot_skip.log`, `build/n2_ref_probe/l17_after_gm_rot_skip.log`, `build/n2_ref_probe/l6_after_gm_rot_skip.log`, `build/n2_ref_probe/l15_after_gm_rot_skip.log`, `build/n2_ref_probe/cli_after_gm_rot_skip.log`, `build/n2_ref_probe/probe_ldp_gm.log`, `build/n2_ref_probe/probe_ldp_gm_444.log`, `build/n2_ref_probe/probe_ldp_gm_hbd.log`, `build/n2_ref_probe/probe_ldp_gm_rest.log`, `build/n2_ref_probe/probes_after_gm_rot_skip.log`, `build/n2_ref_probe/size3_all_gm12.log`, `build/n2_ref_probe/size4_all_gm12.log`, `build/n2_ref_probe/ctest_release_gm12.log`, `build/n2_ref_probe/ctest_asan_gm12.log`.

## Public C ABI contract and CLI diagnostics refresh (P4-12t) (2026-12-31)

Documentation/diagnostic slice: the public C ABI contract comment, the CLI maintainer/usage text and the unsupported-y4m-bit-depth diagnostic were brought back in line with the shipped encoder surface at `706035e`. No encoder decision, prediction, transform, emission or bitstream path was touched; the only behavioural change is the text of one input-parse refusal.

- `src/l20_api/include/cusv1/av1_gpu_enc.h`: the top contract block, the `Av1GpuCfg` field comments (width/height, bitrate, crf, qp, chroma, bit_depth, deblock, cdef, restoration) and the `av1_gpu_enc_create` / `av1_gpu_enc_send_frame` / `av1_gpu_enc_recon` docs were rewritten to the shipped 2026-12-31 surface: 8/10/12-bit 4:2:0, monochrome, 4:4:4 and 4:2:2 keyframes and low-delay P; the generic keyframe grid uses DC_PRED luma and UV_DC_PRED chroma leaves (now a named limitation in the header; the pinned 64x64 8-bit 4:2:0 qp != 0 walk keeps the searched intra decision); 8-bit 4:2:0/mono searched full-RD low-delay P leaf; 10/12-bit 4:2:0/mono 8-bit-downshifted proxy decision with real HBD-plane re-rank; 8/10/12-bit 4:4:4/4:2:2 searched P leaf with real-plane re-rank; skip and luma TX depth decided on the real planes; frame-level TRANSLATION on every tile grid and ROTZOOM where the warped footprint fits the tile's padded window with GLOBALMV windowed-warp leaves (AFFINE not produced); deblock/CDEF/restoration on 8/10/12-bit keyframes and low-delay P; one-pass CBR on 8/10/12-bit single-frame keyframes, all-intra multi-frame and low-delay P (one stateful CBR session across low-delay P frames); crf and preset reserved; two-pass and one-pass VBR not wired. The old claims (keyframe-only 8-bit CBR, low-delay P/10-bit/lossless with bitrate refused, zero-MV 4:4:4/4:2:2 P prediction, 8/10-bit only filters, 12-bit low-delay P and in-loop filters refused) are gone.
- `tools/cli/cli_main.cpp`: stale maintainer header comment replaced with the current session, format, filter, GM, rate-control and tile map; usage text updated for `--qp` (lossless keyframes and lossless low-delay P), `--lossless` (keyframe generic-grid walk and low-delay P WHT leaves) and `--recon` (per-format plane sizes and 2-byte 10/12-bit samples); the `--version` banner now names 8/10/12-bit 4:2:0/mono/4:4:4/4:2:2 keyframes, all-intra and low-delay P, lossless/lossy, multi-tile, deblock/CDEF/restoration and one-pass CBR instead of the old 8-bit keyframe + 10-bit 4:2:0 subset.
- `tools/cli/y4m_reader.cpp`: an unsupported y4m bit depth (e.g. C420p9) now reports "8/10/12-bit 420/422/444/mono only; 9/14/16-bit rejected" instead of the stale "P4-10a: 8-bit and 10-bit 4:2:0 only".
- `src/l20_api/av1_gpu_enc.cpp`: stale internal contract comments corrected (low-delay P session surface, bitrate/CBR surfaces including the qindex-derived HBD lambda, 4:4:4/4:2:2 low-delay P as the searched leaf, 12-bit and 4:4:4/4:2:2 filter coverage, restoration formats).
- `README.md` (readable doc): "what works end-to-end today" now says 8-bit, 10-bit and 12-bit and lossless and lossy, and the filter table row covers keyframes, all-intra clips and low-delay-P frames.
- TDD: the new assertions in `tools/cli/tests/test_cli.cpp` (`P4-8: y4m frame reader`: `err.find("8/10/12-bit 420/422/444/mono") != npos` and `err.find("P4-10a") == npos`) RED on `706035e`: 1 case, 42 assertions, 2 failed (the old message lacked the shipped set and contained P4-10a; red_p4_12t.log); GREEN after the message fix: 42/42 (green_p4_12t.log). The rest of the slice is comments/documentation only (no emitted bits).
- GREEN: full `av1_cli_tests` 79/79 cases, 958,191 assertions (was 958,189; cli_after_p4_12t.log); full Release CTest 25/25 in 259.21 s (ctest_release_gm13.log); full Debug ASan CTest 25/25 in 1094.30 s (ctest_asan_gm13.log); byte-safe GATE unchanged (920,796 B / 442 lines); FATE PASS 32 / FAIL 0 (fate_after_p4_12t.log). The proof-matrix parts and decode probes were not re-run: no encoder path changed (comments plus one input-parse diagnostic only).
- Evidence files: `build/n2_ref_probe/red_p4_12t.log`, `build/n2_ref_probe/green_p4_12t.log`, `build/n2_ref_probe/cli_after_p4_12t.log`, `build/n2_ref_probe/ctest_release_gm13.log`, `build/n2_ref_probe/ctest_asan_gm13.log`, `build/n2_ref_probe/cite_check_p4_12t.log`.

## Switchable interpolation filters on the 8-bit 4:2:0/mono low-delay P leaf (P4-12u) (2026-12-31)

The landed P2-15 interpolation-filter-search (IFS) machinery (IFS_MDS0; the reference ENC_MR arm sets `interpolation_filter = SWITCHABLE` and IFS level 2) is now wired into the production 8-bit 4:2:0/mono low-delay P multi-tile leaf. The slice changes the produced bitstream for that leaf: the P-frame header signals `interpolation_filter = SWITCHABLE` (4) when frame-level global motion is off, and each searched 64x64 inter leaf writes the per-block switchable filter symbol for the decided pack. ROTZOOM frames (`gmBorder > 0`), 4:4:4/4:2:2, 10/12-bit and the pinned legacy 64x64 plain path are unchanged (header remains EIGHTTAP_REGULAR, IFS off, no filter symbol).

- `src/l19_encoder/forced_inter_driver.h`: `F1FrameDecision` gained `interpFilters` (tile-0 decided pack, `y | (x << 16)`, 0 = EIGHTTAP_REGULAR) and `ifs` (1 when the frame header signalled switchable filters).
- `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit 4:2:0/mono pass-1 decision and the restoration pass-2 re-decision set `in.enableIfs = (gmBorder == 0) ? 1 : 0;`; both emission calls pass the matching `switchableInterp` flag; the 8-bit multi-tile P header builds `frame.interpolationFilter = (!enc->chroma444 && !enc->chroma422 && gmBorder == 0) ? 4 : 0;`; tile 0 reports `blk.block_mi.interp_filters` and the `ifs` flag.
- `src/l6_pipeline/inter_emission.h/.cpp`: `writeSearchedInterLeafSymbols` gained trailing defaulted `interpolationFilter`, `interpFilters` and `gmWmtype` parameters; when switchable it sets `g.mbmi[0].interp_filters` and calls `entropy::writeMbInterpFilter` after the mode/MV suffix (`BLOCK_64X64`, `LAST_FRAME`/`NONE_FRAME`, `enable_dual_filter` 0, identity GM default) so `isInterpNeeded` drops the symbol for nontranslation GLOBALMV leaves. Pre-P4-12u callers and streams stay byte-identical.
- `src/l6_pipeline/pipeline.h/.cpp`: `encodeFrameInterQ` gained trailing defaulted `switchableInterp` and `frameGmWmtype`; the searched 64x64 leaf symbol branch passes the pack and the per-slot frame GM model (index 1 = LAST).
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: new test `P4-12u: 8-bit low-delay P 4:2:0 selects switchable interpolation filters` (128x128 4:2:0, 3 frames, 8x8 smooth bilinear blobs translated half a luma pixel per frame, qp 100): keyframe `ifs == 0`; both P frames `ifs == 1`; frame 1 pack `0x10001` (EIGHTTAP_SMOOTH in both directions).

TDD:
- RED (reporting-only step, `red_p4_12u_step1.log`): `P4-12u:*` 1 case, 8 assertions, 5 passed / 3 failed: `d[1].ifs == 1u` (0 vs 1), `d[2].ifs == 1u` (0 vs 1), `d[1].interpFilters == 0x10001u` (0 vs 65537). The `F1FrameDecision` reporting fields were added in the same step because the test reads them, so no separate compile-RED on `f546834` was captured.
- GREEN after wiring IFS into driver, header and emission (`green_p4_12u_l19.log`): 1 case, 8 assertions passed; full l19 suite 71/71 cases, 186,868 assertions; l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191.
- Pre-wiring decision probe (temporary instrumentation, removed): smooth blobs selected `0x10001` (EIGHTTAP_SMOOTH) and `0x20002` (MULTITAP_SHARP) on P frames, e.g. `blobs8_s0p5` P frames packs `0x10001`, `0x20002`, `0x0`; translational random-noise/grid content selected `0x0`.
- Decoder validation (`ifs_decode_probe.log`): 9 synthetic 128x128 4-frame qp100 8-bit 4:2:0 IFS streams (sinusoid and blob content; encoded sizes 549, 719, 1,639, 1,317, 317, 548, 980, 556 and 1,010 B) all encoded rc=0 and both FFmpeg/libdav1d raw and libaom-av1 raw equal `--recon` (`ALL_OK True`).
- GM/restoration probes on the final code: `probe_ldp_gm.py` 22 ALL_OK (`probe_ldp_gm.log`), `probe_ldp_gm_rest.py` 5 ALL_OK (`probe_ldp_gm_rest.log`), `probe_ldp_gm_444.py` 30 ALL_OK (`probe_ldp_gm_444.log`), `probe_ldp_gm_hbd.py` 42 ALL_OK (`probe_ldp_gm_hbd.log`). Static 8-bit 4:2:0 streams now legitimately change bytes at the same size (`ldp8_420_static_128` 2,486 B, `ldp8_rotated_static_128` 2,970 B, `rest_gm_128_static` 4,660 B), so those probe expectations moved False -> True; all still decode to recon under both decoders. Rotated 8-bit 4:2:0 translation frames shrink (e.g. `ldp8_420_translated_384x256` 42,031 -> 38,923 B).
- 16 legacy probes ALL_OK (`probes_after_p4_12u.log`).
- Proof-matrix part 3 (936 cases, 491.7 s) and part 4 (1,392 cases, 732.6 s) re-run in isolated output dirs (`size_matrix_p3_gm14`, `size_matrix_p4_gm14`): 0 failures (cumulative 16,200 cases, 0 failures).
- Full Release CTest 25/25 in 273.11 s (`ctest_release_gm14.log`); full Debug ASan CTest 25/25 in 1110.37 s (`ctest_asan_gm14.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0 (`fate_after_p4_12u.log`); `cite_check` 4313 total / 4280 resolved in-tree / 0 out-of-range / 33 unresolved on the P4-12u doc set (54 files, 5,508,097 B, sha256 `E091A9FD407E7E1C`).
- Evidence files: `build/n2_ref_probe/red_p4_12u_step1.log`, `build/n2_ref_probe/green_p4_12u_l19.log`, `build/n2_ref_probe/l19_after_p4_12u.log`, `build/n2_ref_probe/l17_after_p4_12u.log`, `build/n2_ref_probe/l6_after_p4_12u.log`, `build/n2_ref_probe/l15_after_p4_12u.log`, `build/n2_ref_probe/cli_after_p4_12u.log`, `build/n2_ref_probe/ifs_decode_probe.log`, `build/n2_ref_probe/probe_ldp_gm.log`, `build/n2_ref_probe/probe_ldp_gm_rest.log`, `build/n2_ref_probe/probe_ldp_gm_444.log`, `build/n2_ref_probe/probe_ldp_gm_hbd.log`, `build/n2_ref_probe/probes_after_p4_12u.log`, `build/n2_ref_probe/size3_all_gm14.log`, `build/n2_ref_probe/size4_all_gm14.log`, `build/n2_ref_probe/ctest_release_gm14.log`, `build/n2_ref_probe/ctest_asan_gm14.log`, `build/n2_ref_probe/fate_after_p4_12u.log`, `build/n2_ref_probe/cite_check_p4_12u.log`; scratch content under `build/n2_ref_probe/ifs_probe/`.

Limits: IFS is wired only on the 8-bit 4:2:0/mono low-delay P multi-tile leaf; ROTZOOM frames (`gmBorder > 0`) keep `interpolation_filter = 0`; 4:4:4/4:2:2 and 10/12-bit low-delay P leaves keep EIGHTTAP_REGULAR and write no filter symbol; the pinned legacy 64x64 plain path keeps header 0; `enable_dual_filter` stays 0 (one filter pack used in both directions); the IFS search is the landed IFS_MDS0 MDS0 path; TX types stay DCT_DCT only. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, multi-type TXT search, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Switchable interpolation filters on the 8-bit 4:4:4/4:2:2 low-delay P leaf (P4-12v) (2026-12-31)

The P4-12u switchable-filter wiring is extended to the real 8-bit 4:4:4/4:2:2 low-delay P multi-tile leaf. The 8-bit multi-tile P header now signals `interpolation_filter = SWITCHABLE` (4) whenever frame-level global motion is off (`gmBorder == 0`) for every format on that path; the 4:4:4/4:2:2 proxy decision enables IFS on the real 64x64 luma and the 4:2:0 chroma proxy, the real-plane re-rank scores each candidate with its decided pack through the real-format prediction adapter, and `encodeFrameInterZeroMvChromaQ` writes the per-leaf switchable filter symbol on both pass-1 and restoration pass-2. ROTZOOM frames (`gmBorder > 0`), 10/12-bit low-delay P and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR and write no filter symbol.

- `src/l19_encoder/forced_inter_driver.cpp`: the 8-bit 4:4:4/4:2:2 pass-1 proxy decision sets `in.enableIfs = (gmBorder == 0) ? 1 : 0;`; the 8-bit multi-tile P header sets `frame.interpolationFilter = (gmBorder == 0) ? 4 : 0;`; the 4:4:4/4:2:2 tile-0 result reports `blk.block_mi.interp_filters` and `ifs`; both `encodeFrameInterZeroMvChromaQ` calls (pass-1 and restoration pass-2) pass `(gmBorder == 0) ? 1 : 0` and `gmWmtype`. The P4-12u 4:2:0/mono branch and the pass-2 re-decision are unchanged.
- `src/l6_pipeline/pipeline.h/.cpp`: `encodeFrameInterZeroMvChromaQ` gained trailing defaulted `switchableInterp` and `frameGmWmtype` parameters. Its searched leaf symbol writer passes the SWITCHABLE mode (4), `searchedDecision->block_mi.interp_filters` and the per-slot GM array (index 1 = LAST) to `writeSearchedInterLeafSymbols`; the non-searched fallback passes the same mode with pack 0. Pre-P4-12v callers and streams stay byte-identical.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: new test `P4-12v: 8-bit low-delay P 4:4:4/4:2:2 selects switchable interpolation filters` (128x128 4:4:4 and 4:2:2, 3 frames, 8x8 smooth bilinear blobs translated half a luma pixel per frame, chroma flat 128, qp 100): keyframe `ifs == 0`; both P frames `ifs == 1`; frame 1 pack `0x10001` (EIGHTTAP_SMOOTH both directions) for both formats.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: `P4-12m` expectation updated. With IFS on, the 4:2:2 real-plane re-rank chooses NEWMV at MV (30,16) with EIGHTTAP_SMOOTH (pack 0x10001), which is cheaper than the global-MV candidate, while the frame-level GM model is still applied (`gmApplied == 1`, `gmWmtype == 1`, `ifs == 1`); 4:4:4 keeps NEARESTMV at (32,16) with pack 0. The test title is unchanged; the frame-level GM model is still carried by the header.

TDD:
- RED (`red_p4_12v_step1.log`): `P4-12v:*` 1 case, 16 assertions, 10 passed / 6 failed: for both 4:4:4 and 4:2:2 `d[1].ifs == 1u` (0 vs 1), `d[2].ifs == 1u` (0 vs 1), `d[1].interpFilters == 0x10001u` (0 vs 65537).
- GREEN after wiring driver, header and `encodeFrameInterZeroMvChromaQ` (`green_p4_12v_l19.log`): 1 case, 16 assertions passed, both formats pack 0x10001 (EIGHTTAP_SMOOTH both directions). Full l19 suite 72/72 cases, 186,888 assertions (was 71/71, 186,868); l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191.
- Decoder validation (`ifs_decode_probe_444_422.log`): 6 synthetic 128x128 4-frame qp100 IFS streams - `blobs8_444_ifs` 542 B, `blobs8_444_ifs_rest` 603 B, `sin_444_ifs` 749 B, `blobs8_422_ifs` 542 B, `blobs8_422_ifs_rest` 603 B, `sin_422_ifs` 749 B - all encoded rc=0 and both FFmpeg/libdav1d raw and libaom-av1 raw equal `--recon` (`ALL_OK True`); the two `_rest` streams exercise restoration pass-2.
- GM/restoration probes on the final code: `probe_ldp_gm_444.py` 30 ALL_OK (`probe_ldp_gm_444.log`): static 4:4:4 and 4:2:2 streams now legitimately change bytes at unchanged size (`gm444_static_128` 30,245 B, `gm422_static_128` 20,506 B, `gm444_rotated_static_128` 10,787 B, `gm422_rotated_static_128` 10,784 B), so those four expectation flags moved False -> True; all still decode to recon under both decoders. `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK, `probe_ldp_gm_hbd.py` 42 ALL_OK (ROTZOOM/HBD expectations unchanged). 16 legacy probes ALL_OK (`probes_after_p4_12v.log`); `probe_lossless_rerank.py` reports 9 stream_diff_cases instead of 1 because 8-bit 4:4:4/4:2:2 lossless low-delay P streams now carry the switchable header/symbols (still ALL_OK).
- Proof-matrix part 3 (936 cases, 499.2 s) and part 4 (1,392 cases, 744.8 s) re-run in isolated output dirs (`size_matrix_p3_gm15`, `size_matrix_p4_gm15`): 0 failures (cumulative 16,200 cases, 0 failures).
- Full Release CTest 25/25 in 270.04 s (`ctest_release_gm15.log`); full Debug ASan CTest 25/25 in 1112.05 s (`ctest_asan_gm15.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0 (`fate_after_p4_12v.log`); `cite_check` 4313 total / 4280 resolved in-tree / 0 out-of-range / 33 unresolved on the P4-12v doc set.
- Evidence files: `build/n2_ref_probe/red_p4_12v_step1.log`, `build/n2_ref_probe/green_p4_12v_l19.log`, `build/n2_ref_probe/l19_after_p4_12v.log`, `build/n2_ref_probe/l17_after_p4_12v.log`, `build/n2_ref_probe/l6_after_p4_12v.log`, `build/n2_ref_probe/l15_after_p4_12v.log`, `build/n2_ref_probe/cli_after_p4_12v.log`, `build/n2_ref_probe/ifs_decode_probe_444_422.log`, `build/n2_ref_probe/probe_ldp_gm.log`, `build/n2_ref_probe/probe_ldp_gm_rest.log`, `build/n2_ref_probe/probe_ldp_gm_444.log`, `build/n2_ref_probe/probe_ldp_gm_hbd.log`, `build/n2_ref_probe/probes_after_p4_12v.log`, `build/n2_ref_probe/size3_all_gm15.log`, `build/n2_ref_probe/size4_all_gm15.log`, `build/n2_ref_probe/ctest_release_gm15.log`, `build/n2_ref_probe/ctest_asan_gm15.log`, `build/n2_ref_probe/fate_after_p4_12v.log`, `build/n2_ref_probe/cite_check_p4_12v.log`; scratch content under `build/n2_ref_probe/ifs_probe/`.

Limits: IFS is wired on the 8-bit low-delay P multi-tile leaf for 4:2:0/mono (P4-12u) and 4:4:4/4:2:2 (P4-12v); ROTZOOM frames (`gmBorder > 0`), 10/12-bit low-delay P and the pinned legacy 64x64 plain path keep `interpolation_filter = 0` and write no filter symbol. The 4:4:4/4:2:2 IFS decision runs on the real 64x64 luma plus a 4:2:0 chroma proxy (named deviation: the decision chroma geometry is the 4:2:0 proxy); the real-plane re-rank scores each candidate with its decided pack. `enable_dual_filter` stays 0 (one filter pack used in both directions); the IFS search is the landed IFS_MDS0 path; TX types stay DCT_DCT only. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, multi-type TXT search, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Switchable interpolation filters on the HBD (10/12-bit) low-delay P leaf (P4-12w) (2026-12-31)

The P4-12u/P4-12v switchable-filter wiring is extended to the 10/12-bit low-delay P multi-tile leaf for 4:2:0/mono and 4:4:4/4:2:2. Both HBD proxy decisions enable IFS when frame-level global motion is off (`gmBorder == 0`); the HBD re-rank already predicts each candidate with its decided pack through the 16-bit adapter and scores it on the real HBD planes; the HBD frame header now signals `interpolation_filter = SWITCHABLE` (4) when `gmBorder == 0`; and the HBD 4:2:0/mono and 4:4:4/4:2:2 leaf writers emit the per-leaf filter symbol on both pass-1 and restoration pass-2. ROTZOOM frames (`gmBorder > 0`) and the pinned legacy 64x64 plain path keep EIGHTTAP_REGULAR and write no filter symbol.

- `src/l19_encoder/forced_inter_driver.cpp`: the HBD 4:4:4/4:2:2 proxy decision and the HBD 4:2:0/mono proxy decision set `in.enableIfs = (gmBorder == 0) ? 1 : 0;`; the HBD frame header sets `frame.interpolationFilter = (gmBorder == 0) ? 4 : 0;`; the HBD 4:4:4/4:2:2 tile-0 result, the initial HBD 4:2:0/mono tile-0 result and the post-rerank HBD 4:2:0/mono result report `blk.block_mi.interp_filters` and `ifs`; both pass-1 and restoration pass-2 calls to `encodeFrameInterHbd10Q` and `encodeFrameInterZeroMvChromaHbd10Q` pass `(gmBorder == 0) ? 1 : 0` and `gmWmtype`.
- `src/l6_pipeline/pipeline.h/.cpp`: `encodeFrameInterHbd10Q`, `encodeHbd10InterLeaf` and `encodeFrameInterZeroMvChromaHbd10Q` gained trailing defaulted `switchableInterp` and `frameGmWmtype` parameters. Their leaf symbol writers pass the SWITCHABLE mode (4), the decided pack (`block_mi.interp_filters`; 0 = EIGHTTAP_REGULAR) and the per-slot GM array (index 1 = LAST) to `writeSearchedInterLeafSymbols`; the non-searched fallbacks pass the same mode with pack 0. Pre-P4-12w callers and streams stay byte-identical.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: new test `P4-12w: HBD low-delay P 10/12-bit selects switchable interpolation filters` over 5 configs (10-bit and 12-bit 4:2:0, 10-bit mono, 10-bit 4:4:4, 10-bit 4:2:2), 128x128, 3 frames, qp 100. Sine content on 4:2:0/mono selects pack 0x20002 (MULTITAP_SHARP both directions) on P frame 1; smooth-blob content on 4:4:4/4:2:2 selects pack 0x10001 (EIGHTTAP_SMOOTH both directions). Checks: keyframe `ifs == 0`, both P frames `ifs == 1`, P frame 1 exact pack, and P frame 2 pack direction-equal and in the legal 0..3 filter range.

TDD:
- RED (`red_p4_12w_step1.log`, blob content for every config with expectation 0x10001): `P4-12w:*` 1 case, 40 assertions, 25 passed / 15 failed: for all five configs `d[1].ifs == 1u` (0 vs 1), `d[2].ifs == 1u` (0 vs 1), `d[1].interpFilters == 0x10001u` (0 vs 65537).
- After the wiring landed, the same run showed `ifs == 1` everywhere and the initial blob content choosing pack 0 at tile 0 for 4:2:0/mono (while 4:4:4/4:2:2 chose 0x10001); the test content was then selected per format so both groups exercise a non-regular pack at the reported tile 0 (sine for 4:2:0/mono, smooth blobs for 4:4:4/4:2:2), with the measured packs asserted and added legal-pack checks. GREEN (`green_p4_12w_l19.log`): 1 case, 50 assertions passed. Full l19 suite 73/73 cases, 186,938 assertions (was 72/72, 186,888); l17 205/205, 167,885; l6 579/579, 1,499,098; l15 312/312, 31,611; CLI 79/79, 958,191.
- Decoder validation (`ifs_decode_probe_hbd.log`): 9 synthetic 128x128 4-frame qp100 HBD IFS streams - `hbd10_420_sin_ifs` 757 B, `hbd10_420_sin_ifs_rest` 791 B, `hbd12_420_sin_ifs` 915 B, `hbd10_mono_sin_ifs` 756 B, `hbd10_444_blobs_ifs` 552 B, `hbd10_444_blobs_ifs_rest` 618 B, `hbd10_422_blobs_ifs` 553 B, `hbd12_444_blobs_ifs` 550 B, `hbd12_422_blobs_ifs` 550 B - all encoded rc=0 and both FFmpeg/libdav1d raw and libaom-av1 raw equal `--recon` (`ALL_OK True`); the two `_rest` streams exercise restoration pass-2.
- GM probe on the final code: `probe_ldp_gm_hbd.py` 42 ALL_OK (`probe_ldp_gm_hbd.log`): 7 static HBD streams now legitimately change bytes (`hbd420_10_static_128` 15,735 B, `hbd420_12_static_128` 15,782 B, `hbdmono_10_static_128` 10,815 B, `hbd444_10_static_128` 30,268 B, `hbd422_10_static_128` 20,608 B, `hbd420_10_rotated_static_128` 15,752 B, `hbd444_10_rotated_static_128` 30,209 -> 30,210 B), so those seven expectation flags moved False -> True; all still decode to recon under both decoders. `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK. 16 legacy probes ALL_OK (`probes_after_p4_12w.log`).
- Proof-matrix part 3 (936 cases, 488.1 s) and part 4 (1,392 cases, 730.2 s) re-run in isolated output dirs (`size_matrix_p3_gm16`, `size_matrix_p4_gm16`): 0 failures (cumulative 16,200 cases, 0 failures).
- Full Release CTest 25/25 in 268.94 s (`ctest_release_gm16.log`); full Debug ASan CTest 25/25 in 1113.57 s (`ctest_asan_gm16.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0 (`fate_after_p4_12w.log`); `cite_check` 4313 total / 4280 resolved in-tree / 0 out-of-range / 33 unresolved on the P4-12w doc set.
- Evidence files: `build/n2_ref_probe/red_p4_12w_step1.log`, `build/n2_ref_probe/green_p4_12w_l19.log`, `build/n2_ref_probe/l19_after_p4_12w.log`, `build/n2_ref_probe/l17_after_p4_12w.log`, `build/n2_ref_probe/l6_after_p4_12w.log`, `build/n2_ref_probe/l15_after_p4_12w.log`, `build/n2_ref_probe/cli_after_p4_12w.log`, `build/n2_ref_probe/ifs_decode_probe_hbd.log`, `build/n2_ref_probe/probe_ldp_gm.log`, `build/n2_ref_probe/probe_ldp_gm_rest.log`, `build/n2_ref_probe/probe_ldp_gm_444.log`, `build/n2_ref_probe/probe_ldp_gm_hbd.log`, `build/n2_ref_probe/probes_after_p4_12w.log`, `build/n2_ref_probe/size3_all_gm16.log`, `build/n2_ref_probe/size4_all_gm16.log`, `build/n2_ref_probe/ctest_release_gm16.log`, `build/n2_ref_probe/ctest_asan_gm16.log`, `build/n2_ref_probe/fate_after_p4_12w.log`, `build/n2_ref_probe/cite_check_p4_12w.log`; scratch content under `build/n2_ref_probe/ifs_probe/`.

Limits: IFS is wired on the low-delay P multi-tile leaf for 8-bit and 10/12-bit 4:2:0/mono/4:4:4/4:2:2 (P4-12u, P4-12v, P4-12w); ROTZOOM frames (`gmBorder > 0`) and the pinned legacy 64x64 plain path keep `interpolation_filter = 0` and write no filter symbol. Named deviation unchanged: the HBD IFS search runs on the 8-bit downshifted proxy (real 64x64 luma + 4:2:0 chroma proxy for 4:4:4/4:2:2); the real HBD re-rank scores each candidate with its decided pack. `enable_dual_filter` stays 0 (one filter pack used in both directions); the IFS search is the landed IFS_MDS0 path; TX types stay DCT_DCT only. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, multi-type TXT search, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Multi-type transform search (TXT) on the 8-bit low-delay P leaf (P3-6d) (2026-12-31)

The P3-6b DCT-only TXT fold is replaced by the full `tx_type_search` port and enabled on the production 8-bit 4:2:0/mono low-delay P multi-tile leaf (bitstream change for that leaf: IDTX can now be selected per TX_32X32 TU). The reference ENC_MR cell runs the level-3 TXT controls: reduced_tx_set = 1 (the inter ext-tx set for TX_32X32 is DCT_IDTX: DCT_DCT and IDTX), 6 TXT groups with the depth-1/depth-2 inter group offsets, the 15% inter SATD early exit (`satdEarlyExitThInter = 15`, qp-based threshold scaling off), `txtRateCostTh = 250` (skip a non-DCT type when its tx-type-symbol RDCOST x 1000 exceeds 250x the DCT_DCT cost) and the coefficient/distortion early-exit thresholds (both 0 at this level). For a 64x64 block the ENC_MR inter TX-depth class caps the search at depth 1 (TX_64X64 and 2x2 TX_32X32), so the TXT candidates run on the TX_32X32 TUs; the TX_64X64 depth-0 arm has the DCTONLY ext-tx set and stays DCT_DCT. `InterDecisionInput::enableTxt` gates the search per decision call; the 8-bit 4:2:0/mono pass-1 leaf and its restoration pass-2 re-decision both set it, so every other leaf and caller (keyframes/intra, the pinned legacy 64x64 path, the 8/10/12-bit 4:4:4/4:2:2 leaves, the HBD 4:2:0/mono leaf, the artifact/re-rank proxy decisions) keeps the DCT_DCT-only fold and byte-identical output.

- `src/l6_pipeline/md_core.h`: `FlCtx` gains the TXT controls (`txtGroupInterLt16x16`, `txtGroupInterGtEq16x16`, `txtGroupIntraLt16x16`, `txtGroupIntraGtEq16x16`, `txtEarlyExitDistTh`, `txtEarlyExitCoeffTh`, `txtSatdEarlyExitThIntra`, `txtSatdEarlyExitThInter`, `txtSatdThQWeight`, `txtRateCostTh`, `txtQpBasedThScaling`, `txtQp`, `txsDepth1TxtGroupOffset`, `txsDepth2TxtGroupOffset`) and three `const PicBuf*` views (`txtQuant`/`txtRecCoeff`/`txtRecon`) for the per-tx-type scratch planes; the storage stays owned by the caller (`DecisionState`), keeping `FlCtx` small enough for the value-embedded test fixtures.
- `src/l6_pipeline/md_core.cpp`: `kTxTypeGroup` (6 groups) and `getTxTypeGroup` port the reference group selector (including the depth-1/depth-2 inter offset); `txTypeSearch` replaces `txTypeSearchDctOnly` and ports the reference `tx_type_search`: the DCT_DCT baseline first, then the remaining types filtered by `av1ExtTxUsed[tx_set_type][tx_type]`, the `txtRateCostTh` gate, the SATD early exit, per-type transform/quantization into the `txtQuant[tx_type]`/`txtRecCoeff[tx_type]`/`txtRecon[tx_type]` planes (DCT_DCT uses the candidate's own planes), the TX-domain or spatial-SSE distortion, the coefficient-bit estimate and the coeff/dist early exit, then the best-type commit and `copyTxtData` into the candidate buffers; `transform_type` is recorded per tu (`cand_bf->transform_type[txb_itr]`), the inter chroma type follows luma TU0 (`transform_type_uv` only when `av1ExtTxUsed` admits the type for the chroma tx size), and `performTxPartitioning` calls the full search. `searchDctDctOnly` returns true when TXT is off, for TX_64X64, or when the ext-tx set has no choice.
- `src/l6_pipeline/inter_decision.h/.cpp`: `InterDecisionInput` gains `enableTxt` (default 0). `configureFullRd` sets `fl.txtEnabled` from the ENC_MR `setTxtCtrls(txt, 3)` values only when `enableTxt != 0` (otherwise the P3-6b DCT-only fold) and binds the 16-entry `txtQuant`/`txtRecCoeff`/`txtRecon` views onto `FlCtx`; `DecisionState` owns the scratch storage (`txtQuantStore[16]`, `txtRecCoeffStore[16]`, `txtReconStore[16]`).
- `src/l6_pipeline/pipeline.cpp`: the carried inter emission passes `blk.tx_type[ti]` per luma TU (the writer already emits a tx-type symbol for each coded luma TU; the decoder reads one per coded luma TU) and the chroma transform type `blk.tx_type_uv` to `writeBlockCoeffs`; the carried recon rebuild applies `invTxfm2dAdd32x32` with `blk.tx_type[ti]` per luma TU and `blk.tx_type_uv` for chroma. For inter blocks the decoder derives the chroma transform type from the luma TU0 type (`av1_get_tx_type`), which is what `blk.tx_type_uv` carries.
- `src/l19_encoder/forced_inter_driver.h/.cpp`: `F1FrameDecision` gains `txTypeY`/`txTypeUv` (tile-0 pass-1 `blk.tx_type[0]`/`blk.tx_type_uv`) and `pass2TxTypeY`/`pass2TxTypeUv` (tile-0 restoration pass-2 re-decision `blk2.tx_type[0]`/`blk2.tx_type_uv`). The 8-bit 4:2:0/mono pass-1 leaf sets `in.enableTxt = 1`; the restoration pass-2 re-decision sets it too, after the pass-2 `enableIfs` line (the fix for a divergence found by the decoder probes: pass 2 was DCT-only, so the emitted pass-2 stream carried different transform types/coefficients than the pass-1 recon the restoration drive had filtered).
- `src/l6_pipeline/tests/test_tx_type_search_gates.cpp`: three new tests over the fixture transform/quantizer seams: `P3-6d: multi-type TXT search evaluates IDTX and selects it on RD cost` (DCT_DCT coeff {400,100}, eob 2, 8000 bits, residual distortion 144 vs IDTX coeff {400}, eob 1, 7000 bits, residual distortion 0 -> IDTX wins; transform_type 9, cand/bf transform_type_uv 9, eob 1, bits 7000, dist[0][0] 0, quant[0]/[1] 4/0, rec_coeff[0]/[1] 400/0), `P3-6d: TXT satd early exit skips a worse-SATD tx type` (IDTX dc 600 SATD 600 vs DCT 500: (600-500)*100 = 10000 > 500*15 = 7500 -> IDTX skipped, DCT_DCT wins with eob 2 / 8000 bits / dist 769<<4; with the early exit disabled IDTX is evaluated and wins with eob 1 / 7000 bits / dist 0), and `P3-6d: TXT rate cost threshold skips an expensive tx-type symbol` (inter tx-type rate 1,000,000 -> RDCOST(33847, 1000000, 0)*1000 far exceeds dct_dct_cost*250 -> IDTX skipped, DCT_DCT wins; with rate 0 IDTX wins). Source pins check the TXT/search wiring.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: `P3-6d: 8-bit low-delay P 4:2:0 selects IDTX for a corner TU0 residual` (128x128, 4:2:0, frame-1 residual = 4x4 block of +120 impulses at TU0 origin; asserts keyframe txTypeY/txTypeUv 0, skip 0, txDepth 1, txTypeY 9, txTypeUv 9, mode 13, MV (0,0), fullDist 15,616, totalRate 81,699, chosenCost 7,399,758); `P3-6d: 8-bit low-delay P 4:2:0 SATD early exit keeps DCT_DCT` (impulses at stride 3: positions 0,3,6,9; DCT SATD 6,259 vs IDTX 7,680 so the 15% early exit prunes IDTX; asserts skip 0, txDepth 1, txTypeY 0, txTypeUv 0, mode 13, fullDist 3,092,016, totalRate 112,448, chosenCost 403,211,695); and `P3-6d: restoration pass-2 re-decision carries the TXT transform type` (same corner-impulse fixture with restoration=true: pass-1 txTypeY/txTypeUv 9 and pass-2 pass2TxTypeY/pass2TxTypeUv 9).

TDD:
- RED l6 (`red_p3_6d_l6.log`): all three new tests failed before the port: `P3-6d: multi-type TXT search evaluates IDTX and selects it on RD cost` - 8 failed assertions (bf.transform_type[0] 0 vs 9, cand.transform_type_uv 0 vs 9, bf.transform_type_uv 0 vs 9, eob_y[0] 2 vs 1, bits 8000 vs 7000, dist[0][0] 2304 vs 0, quant[1] 1 vs 0, rec_coeff[1] 100 vs 0); `P3-6d: TXT satd early exit skips a worse-SATD tx type` - 5 failed assertions (transform_type[0] 0 vs 9, cand.transform_type_uv 0 vs 9, eob_y[0] 2 vs 1, bits 8000 vs 7000, dist[0][0] 12304 vs 0); `P3-6d: TXT rate cost threshold skips an expensive tx-type symbol` - transform_type[0] 0 vs 9 (the DCT-only fold never evaluated IDTX). GREEN (`green_p3_6d_l6.log`): `P3-6d:*` 3 cases, 29 assertions passed.
- l19 production tests: `P3-6d:*` two tests (IDTX selection + DCT control) green at 2 cases / 26 assertions (`green_p3_6d_l19.log`); mutation `mut_p3_6d_l19.log` (driver `in.enableTxt = 0`): the IDTX test fails on txTypeY 0 vs 9, txTypeUv 0 vs 9, fullDist 350,704 vs 15,616, totalRate 249,422 vs 81,699, chosenCost 61,378,757 vs 7,399,758 while the DCT control passes (2 cases: 1 passed / 1 failed, 21/26 assertions), showing the tests discriminate the production wiring.
- RED restoration pass-2 regression (`red_p3_6d_pass2_l19.log`, pass-2 `in.enableTxt` temporarily 0): `P3-6d: restoration pass-2 re-decision carries the TXT transform type` 1 case, 9 assertions, 7 passed / 2 failed (`pass2TxTypeY` 0 vs 9, `pass2TxTypeUv` 0 vs 9). GREEN after `in.enableTxt = 1` on the pass-2 re-decision (`green_p3_6d_l19.log`): `P3-6d:*` 3 cases, 35 assertions; full l19 suite 76/76 cases, 186,973 assertions (was 73/73, 186,938).
- Full focused suites after the fix: l6 582/582 cases, 1,499,137 assertions (`l6_final_p3_6d.log`); l17 205/205, 167,885 (`l17_final_p3_6d.log`); l19 76/76, 186,973 (`l19_final_p3_6d.log`); l15 312/312, 31,611 (`l15_final_p3_6d.log`); `av1_cli_tests` 79/79, 958,191 (`cli_final_p3_6d.log`).
- Decoder validation (`probe_p3_6d.py`, `probe_p3_6d_run.log`, old = pre-TXT baseline, new = P3-6d; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 12/12 cases, PROBE_OK=True. Corner-impulse IDTX streams: `imp_420_128` 113 -> 74 B, frame-1 luma SSE old 21,919 -> new 976 (= 15,616/16, the l19 fullDist 15,616); `imp_420_192x128` 124 -> 85 B, SSE 21,919 -> 976; `imp_420_128x256` 134 -> 95 B, SSE 21,919 -> 976; `imp_mono_128` 112 -> 73 B, SSE 21,919 -> 976. Controls: `imp_444_128` 57 -> 57 B / SSE 230,400 unchanged; `imp_420_step3_128` 82 -> 82 B / SSE 193,251 unchanged (= 3,092,016/16, the DCT control's fullDist); `flat_420_128` 58 B / SSE 0 unchanged; `single_imp_420_128` 150 B unchanged; `ramp_420_128` 1,309 -> 1,210 B (SSE 1,570,191 -> 1,575,719); `noise_420_128` 4,036 B unchanged; restoration pass-2 cases: `imp_420_128_full` 125 -> 88 B (SSE 19,114 -> 463), `ramp_420_64_full` 136 B unchanged.
- Legacy probes (`probes_after_p3_6d_run.log`): 16/16 ALL_OK. The four probes exercising the 64x64 filtered P chain initially exposed the restoration pass-2 divergence and pass on the final code: `probe_8bit_tx.py` 38 cases ALL_OK and `probe_8bit_cost.py` 38 ALL_OK (`420_8_ramp_64_q100_full` 3,199 -> 2,426 B, both decoders == recon); `probe_hbd_cost.py` 68 ALL_OK (`420_8_ramp_128_q100_full` 12,339 -> 11,104 B); `probe_hbd_skip.py` 32 ALL_OK (`420_8_128_4f_full_q220` 1,637 -> 1,812 B). Logs: `probe_8bit_tx_after_p3_6d.log`, `probe_8bit_cost_after_p3_6d.log`, `probe_hbd_cost_after_p3_6d.log`, `probe_hbd_skip_after_p3_6d.log`.
- Proof-matrix part 3 (936 cases, 479.5 s) and part 4 (1,392 cases, 724.3 s) re-run in isolated output dirs (`size_matrix_p3_gm17`, `size_matrix_p4_gm17`): 0 failures (cumulative 16,200 cases, 0 failures; `size3_run_gm17.log`, `size4_run_gm17.log`).
- Full Release CTest 25/25 in 262.15 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1115.09 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0 (`fate_after_p3_6d.log`); `cite_check` 4313 total / 4280 resolved in-tree / 0 out-of-range / 33 unresolved on the P3-6d doc set.
- Evidence files: `build/n2_ref_probe/red_p3_6d_l6.log`, `build/n2_ref_probe/green_p3_6d_l6.log`, `build/n2_ref_probe/green_p3_6d_l19.log`, `build/n2_ref_probe/mut_p3_6d_l19.log`, `build/n2_ref_probe/red_p3_6d_pass2_l19.log`, `build/n2_ref_probe/l6_final_p3_6d.log`, `build/n2_ref_probe/l17_final_p3_6d.log`, `build/n2_ref_probe/l19_final_p3_6d.log`, `build/n2_ref_probe/l15_final_p3_6d.log`, `build/n2_ref_probe/cli_final_p3_6d.log`, `build/n2_ref_probe/probe_p3_6d.py`, `build/n2_ref_probe/probe_p3_6d_run.log`, `build/n2_ref_probe/probes_after_p3_6d_run.log`, `build/n2_ref_probe/size3_run_gm17.log`, `build/n2_ref_probe/size4_run_gm17.log`, `build/n2_ref_probe/ctest_release_gm17.log`, `build/n2_ref_probe/ctest_asan_gm17.log`, `build/n2_ref_probe/fate_after_p3_6d.log`, `build/n2_ref_probe/cite_check_p3_6d.log`; scratch content under `build/n2_ref_probe/p3_6d_cli_probe/`.

Limits: TXT is wired only on the 8-bit 4:2:0/mono low-delay P multi-tile leaf (pass-1 and restoration pass-2). Keyframes/intra, the pinned legacy 64x64 path, the 8/10/12-bit 4:4:4/4:2:2 leaves and the HBD 4:2:0/mono leaf keep DCT_DCT only. Under reduced_tx_set = 1 and the ENC_MR inter TX-depth class (depth 1 for 64x64), only TX_32X32 TUs run TXT, and the DCT_IDTX ext-tx set admits only DCT_DCT and IDTX; non-reduced sets (DTT9/ALL16 and the V/H 1D DCT types), intra TXT, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The MD forward transform for all TX types (including IDTX) is the landed N2 estimate (estimateTransformN2), matching the reference full-loop fold. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Multi-type transform search (TXT) on the 8-bit 4:4:4/4:2:2 low-delay P leaf (P3-6e) (2026-12-31)

The P3-6d multi-type TXT search is extended to the real 8-bit 4:4:4/4:2:2 low-delay P multi-tile leaf (bitstream change for that leaf: depth-1 luma TUs can now select IDTX in place of DCT_DCT). The proxy decision on the real 64x64 luma and 4:2:0 chroma proxy keeps its DCT-only fold; the real-plane re-rank (`chooseInterCandidate`/`evaluateLossy8`) scores every candidate on the real 8-bit planes and now searches the transform type per lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls: the tx-type symbol rate gate (`transformTypeRateEstimation`; `RDCOST(fullLambda, tx_type_rate, 0) * 1000` must not exceed 250x the DCT_DCT TU cost), the 15% inter SATD early exit (`(idtx_satd - dct_satd) * 100 > dct_satd * 15`), rejection of a non-DCT type whose eob is 0, and a strict `RDCOST` comparison (`IDTX < DCT`, ties keep DCT_DCT) in which the IDTX tx-type symbol rate joins the non-skip rate (`txTypeBits`). The distortion is the re-rank's raw reconstruction SSE and the lambda is the re-rank's `fullLambda`; the re-rank's scaling is the existing one (not the full-RD `SSE << 4` scaling) - named deviation. `InterRerankInput::txtSearch` gates the search; `InterRerankResult::candTxType[ci][4]` reports the chosen luma types in txOrg raster order (TU0 (0,0), TU1 (32,0), TU2 (0,32), TU3 (32,32)) and the driver copies the winner's types into `blk.tx_type[0..3]` and `blk.tx_type_uv` (chroma TU0 = luma TU0 type).

- `src/l6_pipeline/inter_decision.h/.cpp`: `InterRerankInput::txtSearch` and `InterRerankResult::candTxType[kInterDecisionMaxCands][4]`; `evaluateLossy8` evaluates DCT_DCT and IDTX per depth-1 luma TU (forward transform, SATD, quantize, inverse reconstruction SSE, `txbEstimateCoeffBits` coefficient bits, the IDTX symbol rate) and applies the gates; the chroma TU loop derives its type from the luma TU at the chroma origin (4:4:4: (0,0),(32,0),(0,32),(32,32) -> luma TU0..TU3; 4:2:2: (0,0) -> luma TU0, (0,32) -> luma TU2) and passes it to the forward transform, inverse transform and `txbEstimateCoeffBits` (`txTypeUv`); `chooseInterCandidate` adds `txTypeBits` to the non-skip rate and records `candTxType`, zeroing the types for the skip / no-coefficient arms and for TX depth 0 and lossless.
- `src/l6_pipeline/pipeline.cpp`: `encodeFrameInterZeroMvChromaQ` uses `searchedDecision->tx_type[ti]` for each depth-1 luma TU's `fwdTxfm2d32x32`, `writeBlockCoeffs` (which emits the per-TU tx-type symbol for luma) and `invTxfm2dAdd32x32`, and for each chroma TU uses the type of the luma TU at `(tx << ss_x, ty << ss_y)`; the non-searched (legacy) path keeps DCT_DCT. Depth 0, lossless qindex 0 and skip=1 are unchanged.
- `src/l19_encoder/forced_inter_driver.h/.cpp`: `rrIn.txtSearch = 1` on the 4:4:4/4:2:2 real-plane re-rank; the winner's `rr.candTxType[chosen8][0..3]` is copied into `blk.tx_type[0..3]` and `blk.tx_type_uv`; `F1FrameDecision` gains `txTypeYTu[4]`/`txTypeUvTu[4]` and the leaf reports `txTypeY`/`txTypeUv` plus the per-TU arrays (4:4:4: chroma TU0..3 = luma TU0..3; 4:2:2: chroma TU0 = luma TU0, chroma TU1 = luma TU2). The 4:2:0/mono full-RD leaf reports the same arrays. Restoration pass-2 for 4:4:4/4:2:2 reuses `tileDecisions[t]` (pass-1 decided block), so it emits the same types the restoration drive filtered.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: three new tests over 128x128 4:4:4 and 4:2:2, 2 frames, qindex 100, lambda 33847, frame 0 flat 128:
  * `P3-6e: 8-bit low-delay P 4:4:4/4:2:2 selects IDTX for a corner TU0 residual`: frame 1 = flat 128 + a 4x4 block of +120 impulses at the TU0 origin, chroma flat. Asserts keyframe txTypeY/txTypeUv 0, skip 0, txDepth 1, txTypeY 9, txTypeUv 9, txTypeYTu [9,0,0,0], txTypeUvTu[0] 9 and [1] 0 on both formats.
  * `P3-6e: 8-bit low-delay P 4:4:4/4:2:2 chroma follows the luma TU at its origin`: 4:4:4 bottom-right luma + chroma impulses -> txTypeYTu [0,0,0,9] and txTypeUvTu [0,0,0,9] with txTypeY/txTypeUv 0; 4:2:2 left-middle impulse at luma (0,32) and chroma (0,32) -> txTypeYTu [0,0,9,0] and txTypeUvTu[1] 9 with txTypeY/txTypeUv 0.
  * `P3-6e: 8-bit low-delay P 4:4:4/4:2:2 keeps DCT_DCT on a smooth localized ramp`: frame 1 = 128 + x + y in the top-left 32x32 TU only. Depth 1 localizes the residual to TU0; the DCT_DCT RD cost beats IDTX, so skip 0, txDepth 1 and every reported type is 0 on both formats.

TDD / RED / GREEN
- RED step 1 (`red_p3_6e_step1_build.log`): the tests first failed to compile because `txTypeYTu`/`txTypeUvTu` were not yet members of `F1FrameDecision` (C2039 on both).
- RED step 2 (`red_p3_6e_step2_l19.log`, before the re-rank/emitter changes): 3 cases, 88 assertions, 64 passed / 24 failed. Corner-TU0 fixture (both formats): skip 1 vs 0, txDepth 0 vs 1, txTypeY 0 vs 9, txTypeUv 0 vs 9, txTypeYTu[0] 0 vs 9, txTypeUvTu[0] 0 vs 9. Chroma-mapping fixture (both formats): skip 1 vs 0, txDepth 0 vs 1, 4:4:4 txTypeYTu[3]/txTypeUvTu[3] 0 vs 9, 4:2:2 txTypeYTu[2]/txTypeUvTu[1] 0 vs 9. (Step 2's third test was the initial stride-3 control; with the real transforms the re-rank legitimately prefers IDTX there - DCT SATD 32048 vs IDTX 7680, TU RD cost 44,698,187 vs 13,589,871 - so the final control uses the smooth localized ramp where DCT wins the RD comparison; the gate arithmetic is the same.)
- GREEN (`green_p3_6e_l19.log`): `P3-6e:*` 3 cases, 88 assertions passed; full l19 suite 79/79 cases, 187,061 assertions (was 76/76, 186,973; +3 cases / +88 assertions), with no existing expectation moved.
- Mutation A, driver `rrIn.txtSearch = 0` (`mut_p3_6e_txtoff_l19.log`): 3 cases, 1 passed / 2 failed, 68/88 assertions. Both IDTX tests fail (corner: skip 1 vs 0, txDepth 0 vs 1, txTypeY 0 vs 9, txTypeUv 0 vs 9, txTypeYTu[0]/txTypeUvTu[0] 0 vs 9; chroma mapping: 4:4:4 txTypeYTu[3]/txTypeUvTu[3] 0 vs 9 and 4:2:2 txTypeYTu[2]/txTypeUvTu[1] 0 vs 9) while the DCT ramp control passes. This is also the RED state for the two IDTX tests of the final set.
- Mutation B, the 15% SATD early exit disabled (`mut_p3_6e_satd_l19.log`): the three tests still pass because on the ramp control the RD comparison already favours DCT_DCT (IDTX is not cheaper even when evaluated); the gate is implemented in the TU search but is not the deciding factor on these fixtures.
- Mutation C, emitter chroma mapping forced to luma TU0 for every chroma TU (`probe_p3_6e_mutchroma.py`, `mut_p3_6e_chroma_probe.log`): exactly `mix444_tu3_128` (57 -> 274 B), `mix422_tu2_128` (57 -> 273 B) and `mix422_full_128` (66 -> 299 B) fail `new_ok` (enc/decoders rc 0, both decoders equal each other but differ from `--recon`); the other 11 cases pass. The per-chroma-TU mapping is therefore load-bearing and the probe detects a wrong chroma type.
- Focused suites on the final code: l6 582/582 cases, 1,499,137 assertions (`l6_final_p3_6e.log`); l17 205/205, 167,885 (`l17_final_p3_6e.log`); l19 79/79, 187,061 (`l19_full_p3_6e_step1.log`); l15 312/312, 31,611 (`l15_final_p3_6e.log`); `av1_cli_tests` 79/79, 958,191 (`cli_final_p3_6e.log`).
- Decoder validation (`probe_p3_6e.py`, `probe_p3_6e_run.log`; old = the P3-6d CLI `av1_gpu_cli_p3_6d.exe`, new = the P3-6e CLI `av1_gpu_cli_p3_6e.exe`; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 14/14 cases, PROBE_OK=True. IDTX cases: `imp444_tu0_128` 57 -> 74 B, frame-1 luma SSE 230,400 -> 556; `imp422_tu0_128` 57 -> 74 B, SSE 230,400 -> 556; `mix444_tu3_128` 57 -> 106 B, SSE 230,400 -> 556; `mix422_tu2_128` 57 -> 106 B, SSE 230,400 -> 556; `stride444_128` 57 -> 89 B, SSE 230,400 -> 556; `stride422_128` 57 -> 89 B, SSE 230,400 -> 556. Controls unchanged: `ramp444_128` 67 B / SSE 230; `ramp422_128` 67 B / 230; `flat444_128` 57 B / 0; `flat422_128` 57 B / 0; `noise444_128` 9,336 B / 263,283. Restoration (deblock+CDEF+restoration): `imp444_full_128` 66 -> 87 B, SSE 230,400 -> 244; `mix422_full_128` 66 -> 126 B, SSE 230,400 -> 217; `ramp444_full_128` 78 B / 229 unchanged.
- `probe_p3_6d.py` re-run on the P3-6e CLI (`probe_p3_6d_after_p3_6e.log`): 12/12 after updating its `imp_444_128` control, which the P3-6e wiring supersedes (the 8-bit 4:4:4 corner-TU0 stream now changes 57 -> 74 B, SSE 230,400 -> 556; the 4:2:0/mono cases are unchanged).
- Legacy probes (`probes_after_p3_6e_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK, `probe_ldp_gm_hbd.py` 42 ALL_OK (logs `*_after_p3_6e.log`).
- Proof-matrix part 3 (936 cases, 497.3 s) and part 4 (1,392 cases, 744.6 s) re-run: 0 failures (cumulative 16,200 cases, 0 failures; `size3_run_p3_6e.log`, `size4_run_p3_6e.log`).
- Full Release CTest 25/25 in 261.09 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1134.13 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_6e.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_6e.log`); `cite_check` 4313 total / 4280 resolved in-tree / 0 out-of-range / 33 unresolved on the P3-6e doc set.
- Evidence files: `build/n2_ref_probe/red_p3_6e_step1_build.log`, `red_p3_6e_step2_l19.log`, `green_p3_6e_l19.log`, `mut_p3_6e_txtoff_l19.log`, `mut_p3_6e_satd_l19.log`, `mut_p3_6e_chroma_probe.log`, `l19_full_p3_6e_step1.log`, `l6_final_p3_6e.log`, `l17_final_p3_6e.log`, `l15_final_p3_6e.log`, `cli_final_p3_6e.log`, `probe_p3_6e.py`, `probe_p3_6e_run.log`, `probes_after_p3_6e_run.log`, `size3_run_p3_6e.log`, `size4_run_p3_6e.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_6e.log`, `gate_out_p3_6e.txt`, `cite_check_p3_6e.log`; scratch content under `build/n2_ref_probe/p3_6e_cli_probe/`.

Limits: TXT runs on the 8-bit 4:2:0/mono low-delay P leaf (full-RD `tx_type_search`, P3-6d) and on the 8-bit 4:4:4/4:2:2 low-delay P leaf (real-plane re-rank TXT, P3-6e); keyframes/intra, the pinned legacy 64x64 path and the HBD leaves keep DCT_DCT. Under reduced_tx_set = 1 and the ENC_MR inter TX-depth class (depth 1 for 64x64) only TX_32X32 TUs run TXT and the DCT_IDTX ext-tx set admits only DCT_DCT and IDTX; non-reduced sets (DTT9/ALL16 and the V/H 1D DCT types), intra TXT, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The 4:4:4/4:2:2 re-rank TXT uses the re-rank's raw-SSE/lambda scaling rather than the full-RD `SSE << 4` scaling. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Multi-type transform search (TXT) on the HBD 4:2:0/mono low-delay P leaf (P3-6f) (2026-12-31)

The P3-6d/P3-6e multi-type TXT search is extended to the HBD (10/12-bit) 4:2:0/mono low-delay P multi-tile leaf (bitstream change for that leaf: depth-1 luma TUs can now select IDTX in place of DCT_DCT). The 8-bit downshifted proxy decision keeps its DCT-only fold; the HBD real-plane re-rank (`chooseInterHbdCandidate` / `evaluateHbdLossy`) scores every candidate on the real high-bit-depth planes and now searches the transform type per lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls: the tx-type symbol rate gate (`transformTypeRateEstimation`; `RDCOST(fullLambdaHbd, tx_type_rate, 0) * 1000` must not exceed 250x the DCT_DCT TU cost), the 15% inter SATD early exit (`(idtx_satd - dct_satd) * 100 > dct_satd * 15`), rejection of a non-DCT type whose eob is 0, and a strict `RDCOST` comparison (`IDTX < DCT`, ties keep DCT_DCT) in which the IDTX tx-type symbol rate joins the non-skip rate (`txTypeBits`). The HBD chain is `highbdFwdTxfmHb` (TX_32X32 routes to the same N2 `fwdTxfm2d32x32` with the chosen type), `quantizeFpHb` with the live bit-depth quant table and the default 32x32 scan (shared by DCT_DCT and IDTX in the pinned aom scan table), and `invTxfm2dAddHb32x32` with the chosen type; the distortion is the HBD raw reconstruction SSE and the lambda is the HBD re-rank's `fullLambdaHbd` (the re-rank's existing scaling; not the full-RD `SSE << 4` scaling - named deviation). `InterHbdRerankInput::txtSearch` gates the search; only the HBD 4:2:0/mono leaf sets it, so the HBD 4:4:4/4:2:2 re-rank and its emitter stay DCT_DCT and byte-identical. `InterHbdRerankResult::candHbdTxType[ci][4]` reports the chosen luma types in txOrg raster order (TU0 (0,0), TU1 (32,0), TU2 (0,32), TU3 (32,32)); the driver copies the winner's types into `blk.tx_type[0..3]` and `blk.tx_type_uv` (the single 4:2:0 chroma TU at (0,0) follows luma TU0; mono sets tx_type_uv 0), and reports `txTypeY`/`txTypeUv` plus `txTypeYTu[4]`/`txTypeUvTu[4]`.

- `src/l6_pipeline/inter_decision.h/.cpp`: `InterHbdRerankInput::txtSearch`, `InterHbdRerankResult::candHbdTxType[kInterDecisionMaxCands][4]`; `evaluateHbdLossy` gains `txTypeBitsOut` / `txTypesOut[4]` and evaluates DCT_DCT and IDTX per depth-1 luma TU (HBD forward transform, SATD, `quantizeFpHb`, HBD inverse reconstruction SSE, `txbEstimateCoeffBits` coefficient bits, the IDTX symbol rate) with the rate gate, the 15% SATD early exit, eob-0 rejection and the RDCOST comparison; the HBD chroma TU loop derives its type from the luma TU at the chroma origin and uses it for `ctp.txType`, `invTxfm2dAddHb32x32` and `txbEstimateCoeffBits` (`txTypeUv`); `chooseInterHbdCandidate` adds `txTypeBits` to the non-skip rate and records `candHbdTxType`, zeroing the types for the skip / no-coefficient arms and for TX depth 0 and lossless. The struct `TuEval8` (one evaluated transform type of a depth-1 luma TX_32X32 TU) is shared by the 8-bit and HBD re-rank TXT paths.
- `src/l6_pipeline/pipeline.cpp`: `encodeHbd10InterLeaf` uses `blk.tx_type[ti]` for each depth-1 luma TU's `TxfmParamHb.txType`, `writeBlockCoeffs` (which emits the per-TU tx-type symbol for luma) and `invTxfm2dAddHb32x32`, and `blk.tx_type_uv` for the single 4:2:0 chroma TU's `ctp.txType`, `writeBlockCoeffs` and `invTxfm2dAddHb32x32`. Depth 0 (TX_64X64), lossless qindex 0 and skip=1 are unchanged.
- `src/l19_encoder/forced_inter_driver.cpp`: `hrIn.txtSearch = 1` on the HBD 4:2:0/mono real-plane re-rank (the HBD 4:4:4/4:2:2 re-rank keeps 0); the winner's `hr.candHbdTxType[hbdChosen][0..3]` is copied into `blk.tx_type[0..3]` and `blk.tx_type_uv` (0 for mono); tile-0 reports `txTypeY`/`txTypeUv` plus `txTypeYTu[4]`/`txTypeUvTu[4]` (UvTu[0] = the chroma TU0 type on 4:2:0, all zero on mono). Restoration pass-2 reuses `tileDecisions[tileIndex]` (the pass-1 decided block), so it emits the same types the restoration drive filtered.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: two new tests over 128x128, 2 frames, qindex 100, lambda 33847, frame 0 flat mid (mid = 128 << (bd - 8)):
  * `P3-6f: HBD low-delay P 4:2:0/mono selects IDTX for a corner TU0 residual`: cfgs 10-bit 4:2:0, 12-bit 4:2:0 and 10-bit mono; frame 1 = mid + a 4x4 block of +120<<(bd-8) impulses at the TU0 origin, chroma flat. Asserts keyframe txTypeY/txTypeUv 0, skip 0, txDepth 1, txTypeY 9, txTypeYTu [9,0,0,0]; non-mono txTypeUv 9 and txTypeUvTu[0] 9; mono txTypeUv 0 and txTypeUvTu[0] 0.
  * `P3-6f: HBD low-delay P 4:2:0/mono keeps DCT_DCT on a smooth localized ramp`: cfgs 10-bit 4:2:0 and 10-bit mono; frame 1 = mid + ((x + y) << (bd - 8)) in the top-left 32x32 TU only. Depth 1 localizes the residual to TU0; DCT_DCT wins the RD comparison, so skip 0, txDepth 1, txTypeY/txTypeUv 0 and every per-TU type 0.

TDD / RED / GREEN
- RED (`red_p3_6f_l19.log`, before the HBD re-rank/emitter changes): 2 cases, 72 assertions, 62 passed / 10 failed. Corner test: skips 0 / txDepth 1 already held on the HBD re-rank, so the failures are the types - txTypeY 0 vs 9 and txTypeYTu[0] 0 vs 9 on all three configs (6), plus txTypeUv 0 vs 9 and txTypeUvTu[0] 0 vs 9 on the two non-mono configs (4). Ramp control passed.
- GREEN (`green_p3_6f_l19.log`): `P3-6f:*` 2 cases, 72 assertions passed; full l19 suite 81/81 cases, 187,133 assertions (was 79/79, 187,061; +2 cases / +72 assertions), with no existing expectation moved.
- Mutation A, driver `hrIn.txtSearch = 0` (`mut_p3_6f_txtoff_l19.log`): 2 cases, 1 passed / 1 failed, 62/72 assertions - the corner test fails on txTypeY/txTypeUv/per-TU 0 vs 9 while the ramp control passes. This is also the RED state for the corner test of the final set.
- Mutation B, HBD emitter chroma forced to DCT_DCT (`probe_p3_6f_mutchroma.py`, `mut_p3_6f_chroma_probe.log`): exactly `corner_lc_C420p10` (58 -> 278 B) and `corner_lc_full_C420p10` (67 -> 296 B) fail `new_ok` (enc/decoders rc 0, both decoders equal each other but differ from `--recon`); the other 13 cases pass. The HBD chroma type in the emitter is therefore load-bearing and the probe detects a wrong chroma type.
- Focused suites on the final code: l6 582/582 cases, 1,499,137 assertions (`l6_final_p3_6f.log`); l17 205/205, 167,885 (`l17_final_p3_6f.log`); l19 81/81, 187,133 (`l19_full_p3_6f.log`); l15 312/312, 31,611 (`l15_final_p3_6f.log`); `av1_cli_tests` 79/79, 958,191 (`cli_final_p3_6f.log`).
- Decoder validation (`probe_p3_6f.py`, `probe_p3_6f_run.log`; old = the P3-6e CLI `av1_gpu_cli_p3_6e.exe`, new = the P3-6f CLI `av1_gpu_cli_p3_6f.exe`; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 15/15 cases, PROBE_OK=True. HBD 4:2:0/mono cases: `corner_C420p10` 161 -> 75 B, frame-1 luma SSE 134,433 -> 4,201; `corner_C420p12` 161 -> 75 B, SSE 2,146,145 -> 57,516; `corner_Cmono10` 160 -> 74 B, SSE 134,433 -> 4,201; `corner_lc_C420p10` (luma and chroma TU0 residual) 58 -> 107 B, SSE 3,686,400 -> 4,201; `stride3_C420p10` 58 -> 90 B, SSE 3,686,400 -> 4,201; `stride3_Cmono10` 57 -> 89 B, SSE 3,686,400 -> 4,201. Controls unchanged: `ramp_C420p10` 68 B / SSE 3,427; `ramp_Cmono10` 67 B / 3,427; `flat_C420p10` 58 B / 0; `noise_C420p10` 9,375 B / 4,104,949; HBD 4:4:4/4:2:2 controls `ctrl_C444p10` 57 B / 3,686,400 and `ctrl_C422p10` 58 B / 3,686,400 (byte-identical to P3-6e). Restoration (deblock+CDEF+restoration): `corner_lc_full_C420p10` 67 -> 127 B, SSE 3,686,400 -> 2,253; `corner_full_Cmono10` 167 -> 80 B, SSE 42,571 -> 2,253; `corner_full_C420p12` 174 -> 88 B, SSE 708,672 -> 29,113.
- Legacy probes (`probes_after_p3_6f_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK (logs `*_after_p3_6f.log`).
- Proof-matrix part 3 (936 cases, 525.6 s) and part 4 (1,392 cases, 745.2 s) re-run: 0 failures (cumulative 16,200 cases, 0 failures; `size3_run_p3_6f.log`, `size4_run_p3_6f.log`).
- Full Release CTest 25/25 in 277.50 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1158.30 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_6f.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_6f.log`); `cite_check` 4313 total / 4280 resolved in-tree / 0 out-of-range / 33 unresolved on the P3-6f doc set..
- Evidence files: `build/n2_ref_probe/red_p3_6f_l19.log`, `green_p3_6f_l19.log`, `mut_p3_6f_txtoff_l19.log`, `mut_p3_6f_chroma_probe.log`, `l19_full_p3_6f.log`, `l6_final_p3_6f.log`, `l17_final_p3_6f.log`, `l15_final_p3_6f.log`, `cli_final_p3_6f.log`, `probe_p3_6f.py`, `probe_p3_6f_run.log`, `probes_after_p3_6f_run.log`, `size3_run_p3_6f.log`, `size4_run_p3_6f.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_6f.log`, `gate_out_p3_6f.txt`, `cite_check_p3_6f.log`; scratch content under `build/n2_ref_probe/p3_6f_cli_probe/`.

Limits: TXT runs on the 8-bit 4:2:0/mono low-delay P leaf (full-RD `tx_type_search`, P3-6d), the 8-bit 4:4:4/4:2:2 low-delay P leaf (real-plane re-rank TXT, P3-6e) and the HBD (10/12-bit) 4:2:0/mono low-delay P leaf (HBD real-plane re-rank TXT, P3-6f); the HBD 4:4:4/4:2:2 leaves, keyframes/intra and the pinned legacy 64x64 path keep DCT_DCT. Under reduced_tx_set = 1 and the ENC_MR inter TX-depth class (depth 1 for 64x64) only TX_32X32 TUs run TXT and the DCT_IDTX ext-tx set admits only DCT_DCT and IDTX; non-reduced sets (DTT9/ALL16 and the V/H 1D DCT types), intra TXT, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The HBD 4:2:0/mono re-rank TXT uses the HBD re-rank's raw-SSE / `fullLambdaHbd` scaling rather than the full-RD `SSE << 4` scaling. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Multi-type transform search (TXT) on the HBD 4:4:4/4:2:2 low-delay P leaf (P3-6g) (2026-12-31)

The P3-6d/P3-6e/P3-6f multi-type TXT search is extended to the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P multi-tile leaf (bitstream change for that leaf: depth-1 luma TUs can now select IDTX in place of DCT_DCT, and inter chroma TUs follow the luma type at their origin). The 8-bit downshifted proxy decision keeps its DCT-only fold; the HBD real-plane re-rank (`chooseInterHbdCandidate` / `evaluateHbdLossy`, already generalized to the 4:4:4/4:2:2 plane geometry in P3-6f) now runs with `in.txtSearch` set and evaluates DCT_DCT and IDTX per lossy depth-1 luma TX_32X32 TU under the ENC_MR level-3 TXT controls: the tx-type symbol rate gate (`transformTypeRateEstimation`; `RDCOST(fullLambdaHbd, tx_type_rate, 0) * 1000` must not exceed 250x the DCT_DCT TU cost), the 15% inter SATD early exit (`(idtx_satd - dct_satd) * 100 > dct_satd * 15`), rejection of a non-DCT type whose eob is 0, and a strict `RDCOST` comparison (`IDTX < DCT`, ties keep DCT_DCT) in which the IDTX tx-type symbol rate joins the non-skip rate (`txTypeBits`). The HBD chain is `highbdFwdTxfmHb` (TX_32X32 with the chosen type), `quantizeFpHb` with the live bit-depth quant table and the default 32x32 scan, and `invTxfm2dAddHb32x32` with the chosen type; the distortion is the HBD raw reconstruction SSE and the lambda is the HBD re-rank's `fullLambdaHbd` (the re-rank's existing scaling; not the full-RD `SSE << 4` scaling - named deviation). The chroma TUs map the luma type at their origin via `ssx/ssy` (`av1_get_tx_type`): 4:4:4 chroma TUs (0,0),(32,0),(0,32),(32,32) map 1:1 to luma TU0..TU3; 4:2:2 chroma TU0 (0,0) maps to luma TU0 and chroma TU1 (0,32) maps to luma TU2 at (0,32). `InterHbdRerankResult::candHbdTxType[ci][4]` reports the chosen luma types in txOrg raster order; the driver copies the winner's types into `blk.tx_type[0..3]` and `blk.tx_type_uv` and reports `txTypeY`/`txTypeUv` plus `txTypeYTu[4]`/`txTypeUvTu[4]`.

- `src/l6_pipeline/pipeline.cpp`: `encodeFrameInterZeroMvChromaHbd10Q` uses `searchedDecision->tx_type[ti]` (DCT_DCT when not searched) for each depth-1 luma TU's `TxfmParamHb.txType`, `writeBlockCoeffs` (which emits the per-TU tx-type symbol for luma) and `invTxfm2dAddHb32x32`, and the luma type at the chroma TU origin (`lumaTi = (ty / 32) * 2 + ((tx << ssx) / 32)`, `ssx = chroma444 ? 0 : 1`) for each chroma TU's `ctp.txType`, `writeBlockCoeffs` and `invTxfm2dAddHb32x32`. Depth 0 (TX_64X64), lossless qindex 0, skip=1 and the non-searched path are unchanged. (`src/l6_pipeline/inter_decision.h/.cpp` needed no change: P3-6f's `evaluateHbdLossy` TXT path already covers the 4:4:4/4:2:2 geometry, including the per-chroma-TU mapping.)
- `src/l19_encoder/forced_inter_driver.cpp`: `hrIn.txtSearch = 1` on the HBD 4:4:4/4:2:2 real-plane re-rank (the 4:2:0/mono leaf keeps its own `txtSearch = 1`); the winner's `hr.candHbdTxType[hbdChosen][0..3]` is copied into `blk.tx_type[0..3]` and `blk.tx_type_uv` (luma TU0); tile-0 reports `txTypeY` = `blk.tx_type[0]`, `txTypeUv` = `blk.tx_type_uv`, `txTypeYTu[ti]` = `blk.tx_type[ti]`, and `txTypeUvTu`: 4:4:4 per-TU 1:1 to luma TU0..TU3, 4:2:2 UvTu[0] = luma TU0 and UvTu[1] = luma TU2 (rest 0). Restoration pass-2 reuses `tileDecisions[tileIndex]` (the pass-1 decided block), so it emits the same types the restoration drive filtered.
- `src/l19_encoder/tests/test_forced_inter_driver.cpp`: three new tests over 128x128, 2 frames, qindex 100, lambda 33847, frame 0 flat mid (mid = 128 << (bd - 8)):
  * `P3-6g: HBD low-delay P 4:4:4/4:2:2 selects IDTX for a corner TU0 residual`: cfgs 10-bit 4:4:4, 12-bit 4:4:4 and 10-bit 4:2:2; frame 1 = mid + a 4x4 block of +120<<(bd-8) impulses at the TU0 origin, chroma flat. Asserts keyframe txTypeY/txTypeUv 0, skip 0, txDepth 1, txTypeY 9, txTypeUv 9, txTypeYTu [9,0,0,0], txTypeUvTu [9,0,0,0] (chroma TU0 follows luma TU0).
  * `P3-6g: HBD low-delay P 4:4:4/4:2:2 chroma follows the luma TU at its origin`: cfgs 10-bit 4:4:4 and 10-bit 4:2:2. 4:4:4: bottom-right luma and chroma impulses at (32,32) make luma TU3 and chroma TU3 IDTX while TU0..2 stay DCT_DCT. 4:2:2: left-middle luma and chroma impulses at (0,32) make luma TU2 IDTX and chroma TU1 follow luma TU2 while chroma TU0/luma TU0 stay DCT_DCT. Asserts skip 0, txDepth 1, txTypeY/txTypeUv 0 and the per-TU types (4:4:4 YTu [0,0,0,9], UvTu [0,0,0,9]; 4:2:2 YTu [0,0,9,0], UvTu [0,9,0,0]).
  * `P3-6g: HBD low-delay P 4:4:4/4:2:2 keeps DCT_DCT on a smooth localized ramp`: cfgs 10-bit 4:4:4 and 10-bit 4:2:2; frame 1 = mid + ((x + y) << (bd - 8)) in the top-left 32x32 TU only. Depth 1 localizes the residual to TU0; DCT_DCT wins the RD comparison, so skip 0, txDepth 1, txTypeY/txTypeUv 0 and every per-TU type 0.

TDD / RED / GREEN
- RED (`red_p3_6g_l19_full.log`, before the re-rank/emitter changes): 3 cases, 111 assertions, 87 passed / 24 failed (1 passed / 2 failed). Corner test, all three cfgs (18): skip 0 vs 1, txDepth 1 vs 0, txTypeY 0 vs 9, txTypeUv 0 vs 9, txTypeYTu[0] 0 vs 9, txTypeUvTu[0] 0 vs 9. Mapping test: 4:4:4 (4) skip 0 vs 1, txDepth 1 vs 0, txTypeYTu[3] 0 vs 9, txTypeUvTu[3] 0 vs 9; 4:2:2 (2) txTypeYTu[2] 0 vs 9, txTypeUvTu[1] 0 vs 9 (skip 0 / txDepth 1 already held there). Ramp control passed.
- GREEN (`green_p3_6g_l19.log`): `P3-6g:*` 3 cases, 111 assertions passed; full l19 suite 84/84 cases, 187,244 assertions (was 81/81, 187,133; +3 cases / +111 assertions), with no existing expectation moved.
- Mutation A, driver `hrIn.txtSearch = 0` on the HBD 4:4:4/4:2:2 re-rank (`mut_p3_6g_txtoff_l19.log`): 3 cases, 1 passed / 2 failed, 87/111 assertions, 24 failed - the same failure tally as RED; the ramp control passes.
- Mutation B, HBD 4:4:4/4:2:2 emitter chroma forced to DCT_DCT (`probe_p3_6g_mutchroma.py`, `mut_p3_6g_chroma_probe.log`): cases=20 failed=7 ALL_OK=False PROBE_OK=False. Exactly `corner_lc_C444p10` (57 -> 278 B), `corner_lc_C422p10` (58 -> 278 B), `map_C444p10` (57 -> 277 B), `map_C422p10` (58 -> 278 B), `corner_lc_full_C444p10` (66 -> 296 B), `map_full_C444p10` (66 -> 315 B) and `map_full_C422p10` (67 -> 302 B) fail `new_ok` (enc/decoders rc 0, both decoders equal each other but differ from `--recon`); the other 13 cases pass. The per-chroma-TU mapping is load-bearing and the probe detects a wrong chroma type.
- Focused suites on the final code: l6 582/582 cases, 1,499,137 assertions (`l6_final_p3_6g.log`); l17 205/205, 167,885 (`l17_final_p3_6g.log`); l19 84/84, 187,244 (`l19_full_p3_6g.log`); l15 312/312, 31,611 (`l15_final_p3_6g.log`); `av1_cli_tests` 79/79, 958,191 (`cli_final_p3_6g.log`).
- Decoder validation (`probe_p3_6g.py`, `probe_p3_6g_run.log`; old = the P3-6f CLI `av1_gpu_cli_p3_6f.exe`, new = the P3-6g CLI `av1_gpu_cli_p3_6g.exe`; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 20/20 cases, PROBE_OK=True. HBD 4:4:4/4:2:2 cases: `corner_C444p10` 57 -> 74 B, frame-1 luma SSE 3,686,400 -> 4,201; `corner_C444p12` 161 -> 75 B, SSE 2,146,145 -> 57,516; `corner_C422p10` 58 -> 75 B, SSE 3,686,400 -> 4,201; `corner_C422p12` 161 -> 75 B, SSE 2,146,145 -> 57,516; `corner_lc_C444p10` 57 -> 107 B (SSE 4,201); `corner_lc_C422p10` 58 -> 108 B (SSE 4,201); `map_C444p10` 57 -> 106 B (SSE 4,201); `map_C422p10` 58 -> 107 B (SSE 4,201); `stride3_C444p10` 57 -> 89 B (SSE 4,201); `stride3_C422p10` 58 -> 90 B (SSE 4,201). Controls unchanged: `ramp_C444p10` 67 B / SSE 3,427; `ramp_C422p10` 68 B / SSE 3,427; `flat_C444p10` 57 B / 0; `noise_C444p10` 9,374 B / 4,104,949; `ctrl_C420p10` 75 B / 4,201, `ctrl_C420p12` 75 B / 57,516 and `ctrl_Cmono10` 74 B / 4,201 (byte-identical to P3-6f). Restoration (deblock+CDEF+restoration): `corner_lc_full_C444p10` 66 -> 127 B, SSE 3,686,400 -> 2,253; `map_full_C444p10` 66 -> 127 B, SSE 1,768; `map_full_C422p10` 67 -> 128 B, SSE 1,812.
- Legacy probes (`probes_after_p3_6g_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK (logs `*_after_p3_6g.log`).
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 482.4 s (`size3_run_p3_6g.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 720.1 s (`size4_run_p3_6g.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 264.14 s (`ctest_release_gm17.log`, run 2027-01-01 04:39); full Debug ASan CTest 25/25 in 1123.98 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_6g.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_6g.log`); `cite_check` 4313 total / 4280 resolved in-tree / 0 out-of-range / 33 unresolved on the P3-6g doc set.
- Evidence files: `build/n2_ref_probe/red_p3_6g_l19_full.log`, `green_p3_6g_l19.log`, `mut_p3_6g_txtoff_l19.log`, `mut_p3_6g_chroma_probe.log`, `l19_full_p3_6g.log`, `l6_final_p3_6g.log`, `l17_final_p3_6g.log`, `l15_final_p3_6g.log`, `cli_final_p3_6g.log`, `probe_p3_6g.py`, `probe_p3_6g_run.log`, `probes_after_p3_6g_run.log`, `size3_run_p3_6g.log`, `size4_run_p3_6g.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_6g.log`, `gate_out_p3_6g.txt`, `cite_check_p3_6g.log`; scratch content under `build/n2_ref_probe/p3_6g_cli_probe/`.

Limits: TXT runs on the 8-bit 4:2:0/mono low-delay P leaf (full-RD `tx_type_search`, P3-6d), the 8-bit 4:4:4/4:2:2 low-delay P leaf (real-plane re-rank TXT, P3-6e), the HBD (10/12-bit) 4:2:0/mono low-delay P leaf (HBD real-plane re-rank TXT, P3-6f) and the HBD (10/12-bit) 4:4:4/4:2:2 low-delay P leaf (HBD real-plane re-rank TXT, P3-6g); keyframes/intra and the pinned legacy 64x64 path keep DCT_DCT. Under reduced_tx_set = 1 and the ENC_MR inter TX-depth class (depth 1 for 64x64) only TX_32X32 TUs run TXT and the DCT_IDTX ext-tx set admits only DCT_DCT and IDTX; non-reduced sets (DTT9/ALL16 and the V/H 1D DCT types), intra TXT, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The HBD re-rank TXT (4:2:0/mono and 4:4:4/4:2:2) uses the HBD re-rank's raw-SSE / `fullLambdaHbd` scaling rather than the full-RD `SSE << 4` scaling. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra multi-type transform search (TXT) on the 8-bit keyframe 16x16/8x8 luma leaves (P3-7a) (2026-12-31)

The keyframe grid walk's lossy luma leaves at TX_16X16 (`encodeKeyframeGridLeaf16`) and TX_8X8 (`encodeKeyframeGridLeaf8`) now run the reference intra `tx_type_search` instead of fixed DCT_DCT (bitstream change for partial-edge keyframes: luma TUs can select a non-DCT type and signal it with the intra tx-type symbol). Allintra ENC_MR selects `txt_level = 2` (enc_mode_config.c:10058-10069; ENC_MR = -1 <= ENC_M3): TXT enabled, all intra groups MAX_TX_TYPE_GROUP, `satd_early_exit_th_intra = 20`, `satd_th_q_weight = 1` and `txt_rate_cost_th = 250`; the qp-based threshold scaling is off at ENC_MR (enc_handle.c:3768-3781), so the intra SATD early exit is the fixed 20%. Under `reduced_tx_set = 1` and `is_inter = 0` the intra DTT4_IDTX set is `{DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST, IDTX}`; the reference group order walks DCT_DCT (group 0), ADST_ADST (group 2), ADST_DCT and DCT_ADST (group 3), then IDTX (group 4; FLIPADST_FLIPADST is filtered out by av1_ext_tx_used). MD stage 3 has spatial SSE enabled for all-intra (`spatial_sse_full_loop_level = 3`, enc_mode_config.c:10108), so the reference takes the reconstruction-SSE arm: the distortion is the TU reconstruction SSE `<< 4`, the rate is `txbEstimateCoeffBits` (which includes the tx-type symbol estimate) over the frame-start default keyframe rate tables built by `buildDefaultInterRateTables` (`mds_fast_coeff_est_level = 1`, subres step 0), the pre-transform gate uses `transformTypeRateEstimation` (`RDCOST(lambda, rate, 0) * 1000` must not exceed 250x the DCT_DCT TU cost), a non-DCT type with eob 0 is rejected, the early distortion prune and strict RDCOST apply (ties keep DCT_DCT), and the keyframe full lambda is `rdliteLambda` (the reference 8-bit KEY_FRAME RD multiplier: 29,748 at qindex 100). The reference's tx-type table is used as-is: for TX_8X8 under reduced_tx_set = 1 the DTT4_IDTX row is not populated (`use_intra_ext_tx_for_txsize[2][TX_8X8] = 0`, md_rate_estimation.h:145-149), so its tx-type estimate is 0 exactly as in the reference.

- `src/l6_pipeline/pipeline.cpp`: `KeyframeGridCtx` gains `txtTables` (heap `InterRateTables` built once per keyframe encode) and `txtLambda`; `initKeyframeTxt` runs in both `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeTilesQ` (single-tile, multi-tile and all-intra multi-frame keyframes). `chooseIntraLumaTxt<B>` evaluates the five DTT4_IDTX candidates per luma TU with `intraTxtTransform<B>` (TX_16X16/TX_8X8 forward transform, `quantizeFp16x16`/`quantizeFp8x8` and the default scan), `l16_rdo::satd` for the 20% early exit, `invTxfm2dAdd16x16`/`invTxfm2dAdd8x8` for the reconstruction SSE and `txbEstimateCoeffBits` for the coefficient rate. `encodeKeyframeGridLeaf16` and `encodeKeyframeGridLeaf8` use the chosen type for `writeBlockCoeffs` (luma tx-type symbol), the inverse transform and the reconstruction; keyframe chroma stays DCT_DCT (UV_DC_PRED derives DCT_DCT and chroma emits no tx-type symbol). 64x64 leaves (TX_64X64 DCTONLY), lossless qindex 0, HBD keyframe leaves, all low-delay P leaves and the legacy 64x64 path are unchanged.
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`: the walk/read-back helper accepts source-plane overrides, reads the luma tx-type symbol through `readBlockCoeffs`'s `tx_type_out`, and supports the 8x8 leaves (blocksize, UV mode, filter-intra flag, TX_8X8 chain and recursive 16->8 split). Four new tests:
  * `P3-7a: keyframe 16x16 leaf luma runs intra TXT and selects IDTX for a corner impulse`: 128x96 4:2:0, 2 frames, frame 1 flat 128 with a +120 impulse at (0,64) (leaf index 2); expects tileSize > 0, 18 leaves, leaf 0 (64x64) DCT_DCT, leaf 2 IDTX, eob > 0 and reconstructed impulse pixel > 200, plus the full read-back CDF and coefficient equality checks.
  * `P3-7a: keyframe 16x16 leaf luma keeps DCT_DCT on a smooth cosine residual`: same geometry with a 60-amplitude 2D DCT-II (1,1) cosine bump in leaf (0,64); expects 18 leaves, leaf 2 DCT_DCT and eob > 0.
  * `P3-7a: keyframe 8x8 leaf luma runs intra TXT and selects IDTX for a corner impulse`: 72x72 mono, frame 1 flat 128 with a +120 impulse at (64,0) (leaf index 1); expects 18 leaves, leaf 0 DCT_DCT, leaf 1 IDTX, eob > 0 and reconstructed impulse pixel > 200.
  * `P3-7a: keyframe 8x8 leaf luma keeps DCT_DCT on a smooth cosine residual`: 72x72 mono with an 8x8 cosine bump in leaf (64,0); expects 18 leaves, leaf 1 DCT_DCT and eob > 0.

TDD / RED / GREEN
- RED (`red_p3_7a_l6.log`, corrected test file against the P3-6g `pipeline.cpp`): 4 cases / 880 assertions, 2 passed / 2 failed, 878 passed / 2 failed assertions (the two corner-impulse tests: `types[2]` 0 vs 9 at leaf16 and `types[1]` 0 vs 9 at leaf8; both smooth controls passed).
- GREEN (`green_p3_7a_l6.log`): `P3-7a:*` 4 cases, 880 assertions passed; full l6 suite 586/586 cases, 1,500,371 assertions (was 582/582, 1,499,137; +4 cases / +1,234 assertions), with no existing expectation moved.
- Mutation, candidate list forced to DCT_DCT only (`kCand[5] = {0, 0, 0, 0, 0}`, `mut_p3_7a_txtoff_l6.log`): 4 cases, 2 passed / 2 failed, 880 assertions, 878 passed / 2 failed - exactly the two corner-impulse tests (`types[2]` 0 vs 9 and `types[1]` 0 vs 9); both smooth controls pass.
- Focused suites on the final code: l6 586/586 cases, 1,500,371 assertions (`l6_final_p3_7a.log`); l19 84/84, 187,244 (`l19_full_p3_7a.log`); l17 205/205, 167,885 (`l17_final_p3_7a.log`); l15 312/312, 31,611 (`l15_final_p3_7a.log`); `av1_cli_tests` 79/79, 958,161 (`cli_final_p3_7a.log`).
- Decoder validation (`probe_p3_7a.py`, `probe_p3_7a_run.log`; old = the P3-6g CLI `av1_gpu_cli_p3_6g.exe`, new = the P3-7a CLI `av1_gpu_cli_p3_7a.exe`; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 19/19 cases, PROBE_OK=True. 128x96 leaf16 corner impulse: `leaf16_imp_C420` 102 -> 74 B, frame-1 luma SSE 4,071 -> 16; `leaf16_imp_C444` 101 -> 72 B; `leaf16_imp_C422` 100 -> 72 B; `leaf16_imp_Cmono` 95 -> 66 B. 72x72 leaf8 corner impulse: `leaf8_imp_C420` 91 -> 76 B, SSE 1,116 -> 16; `leaf8_imp_C444` 89 -> 74 B; `leaf8_imp_C422` 89 -> 74 B; `leaf8_imp_Cmono` 83 -> 69 B. Multi-tile: `tile16_imp_C420_2x1` 114 -> 86 B, SSE 4,071 -> 16; `tile16_imp_C444_2x1` 113 -> 85 B. Full filter chain: `full16_imp_C420` 114 -> 87 B, SSE 2,175 -> 7. All-intra 2-frame: `multi16_imp_C420` 102 -> 74 B. Controls unchanged (byte-identical to P3-6g): `leaf16_cos_C420` 77 B / SSE 42, `leaf8_cos_C420` 78 B / SSE 32, `ctrl128_imp_C420/C444/C422/Cmono` 50/48/48/48 B / SSE 14,400, `ctrl_hbd_leaf16_C420p10` 102 B / SSE 66,293.
- Named artifact re-baseline (`regen_p3_7a_artifacts.log`): the two committed lossy partial-edge keyframe artifacts that contain 16x16 leaves were regenerated from the committed CLI grid fixture (Y = (3c + 5r + 11) & 0xff, U = (7c + 3r + 29) & 0xff, V = 255 - U, `--qp 100`); the P3-6g CLI reproduces both old committed artifacts and recon raws byte-for-byte, so the fixture is exact. `structural_keyframe_176x144.obu` 7,315 B sha256 `193CE2320ED71250D5CBB599ACD2357FFF7FD660F8C89F72E6693B477145522C` -> 7,309 B sha256 `68A90E3F292C9C20017F5083595BE521FC3E372DE93C482F8D717740FFFA05FD`; `keyframe_176x144_recon.raw` 38,016 B sha256 `7B8A7EAD1A59FF8E9AF6B925AE024B3403791A7874160C82DFDD3DB279FDD090` -> `C359C20235146484ECD83AA4B8F6B5D73CDB728BE39351D41434E1C5697314E7`. `structural_keyframe_1280x720.obu` 241,216 B sha256 `506680727F5BC8CD305904396089AEA7B6A6C187E33CB31742364DB79FCE6377` -> 241,198 B sha256 `5C2577C04D26A2BE52192F487816DFBD55C7B116C2824927B5EA8A215E598FB1`; `keyframe_1280x720_recon.raw` 1,382,400 B sha256 `456EBF845835E5A2AA8837984B6B83B43AD8B66D3E014CA9DACF79C1F8EC4A88` -> `3E28B1A05095537AF42C42A7292C1292C048C29B1635BAEA50DC183AA6D82EB3`. All other committed artifacts are unchanged (176x168 and the 64-multiple/tile keyframes have only 64x64 leaves; lossless, HBD and inter/low-delay P artifacts do not take the 8-bit keyframe leaf16/leaf8 path). `tools/conformance_matrix.ps1` re-run: PASS 72 / FAIL 0 / SKIP 0, doc refreshed (B-18 size 7,315 -> 7,309; B-19 241,216 -> 241,198; the rerun also fixes forward two stale rows: A-06 `structural_keyframe_color4.obu` 214 -> 209 B - the artifact has been 209 B in the tree while the doc said 214 - and ST-01 `verify_stream` exit 1 -> 3).
- Legacy probes (`probes_after_p3_7a_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK (logs `*_after_p3_7a.log`).
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 509.1 s (`size3_run_p3_7a.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 761.0 s (`size4_run_p3_7a.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 279.32 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1156.79 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_7a.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_7a.log`); `cite_check` 4321 total / 4288 resolved in-tree / 0 out-of-range / 33 unresolved.
- Evidence files: `build/n2_ref_probe/red_p3_7a_l6.log`, `green_p3_7a_l6.log`, `mut_p3_7a_txtoff_l6.log`, `l6_final_p3_7a.log`, `l19_full_p3_7a.log`, `l17_final_p3_7a.log`, `l15_final_p3_7a.log`, `cli_final_p3_7a.log`, `probe_p3_7a.py`, `probe_p3_7a_run.log`, `probes_after_p3_7a_run.log`, `size3_run_p3_7a.log`, `size4_run_p3_7a.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_7a.log`, `gate_out_p3_7a.txt`, `cite_check_p3_7a.log`; scratch content under `build/n2_ref_probe/p3_7a_cli_probe/`.

Limits: intra TXT runs on the 8-bit keyframe 16x16 and 8x8 lossy luma leaves (reduced_tx_set = 1, allintra ENC_MR txt_level 2; DTT4_IDTX: DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX; single-tile and multi-tile, all-intra multi-frame). Keyframe 64x64 leaves (TX_64X64 DCTONLY), HBD keyframe leaves, keyframe chroma (UV_DC_PRED derives DCT_DCT) and the pinned legacy 64x64 path keep DCT_DCT. Keyframe intra mode search (DC_PRED is fixed on every leaf), non-reduced tx sets, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra multi-type transform search (TXT) on the HBD keyframe 16x16/8x8 luma leaves (P3-7b) (2026-12-31)

The P3-7a intra TXT search is extended to the HBD (10/12-bit) keyframe grid walk. `encodeFrameKeyframeGridHbd10Q` builds the frame-start default keyframe rate tables and the HBD keyframe full lambda once, and its `leaf16` (TX_16X16) and `leaf8` (TX_8X8) lossy luma paths now call `chooseIntraLumaTxtHb<16/8>` instead of fixed DCT_DCT (bitstream change for HBD partial-edge keyframes: luma TUs can select a non-DCT type and signal it with the intra tx-type symbol). The reference controls are the same as P3-7a: allintra ENC_MR `txt_level = 2` (enc_mode_config.c:10058-10069), the DTT4_IDTX set `{DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST, IDTX}` in reference group order (DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX), rate gate 250 against `dct_dct_cost`, fixed 20% intra SATD early exit (`satd_early_exit_th_intra = 20`, `satd_th_q_weight = 1`; qp-based threshold scaling off at ENC_MR), rejection of a non-DCT type with eob 0, the early distortion prune and strict RDCOST (ties keep DCT_DCT). On the HBD chain the forward transform is `highbdFwdTxfmHb` with the chosen type (`TxfmParamHb` TX_16X16/TX_8X8, live bd, isHbd 1), quantization is `quantizeFpHb` (log scale 0), the inverse is `invTxfm2dAddHb` and the distortion is the HBD reconstruction SSE `<< 4` (MD stage 3 spatial SSE is on for all-intra). The rate is `txbEstimateCoeffBits` over the frame-start default keyframe rate tables (`buildDefaultInterRateTables`; `mds_fast_coeff_est_level = 1`, subres step 0), which includes the tx-type estimate; the pre-transform gate uses `transformTypeRateEstimation`. The full lambda is the HBD keyframe `full_lambda_md[1]` (md_process.c:730-765) via `keyframeHbdLambda`: `compute_rd_mult` at EB_TEN_BIT for the KEY_FRAME update type (the 10-bit `rd_frame_type_factor` row and qtx table) times 16; allintra ENC_MR has `lambda_weight` 0, `lambda_scale_factor[KF]` 128 and temporal layer 0, so the stats-based modulation does not scale it (the 8-bit keyframe lambda is not used for HBD). The reference TX_8X8 reduced DTT4_IDTX rate row is still 0 (`use_intra_ext_tx_for_txsize[2][TX_8X8] = 0`, md_rate_estimation.h:145-149).

- `src/l6_pipeline/pipeline.cpp`: `keyframeHbdLambda` (the HBD KEY_FRAME full lambda); `intraTxtTransformHb<B>` (TxfmParamHb forward + `quantizeFpHb`), `intraTxtReconHb<B>` (`invTxfm2dAddHb` + HBD SSE) and `chooseIntraLumaTxtHb<B>` (the five-candidate DTT4_IDTX search, mirroring P3-7a on the HBD chain). `encodeFrameKeyframeGridHbd10Q` allocates `txtTables`/`txtLambda` once for qindex > 0 and its `leaf16`/`leaf8` lossy luma paths use the chosen type for `writeBlockCoeffs` (luma tx-type symbol), the inverse transform and the reconstruction; keyframe chroma stays DCT_DCT. 64x64 leaves (TX_64X64 DCTONLY, HBD included), lossless q0, the 8-bit keyframe leaves (P3-7a), all low-delay P leaves and the legacy 64x64 path are unchanged.
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp`: a compact `TxtRun`/`runTxt` helper and two stream read-back oracles (`readTxtTile16x16` for a 4:2:0 16x16 leaf, `readTxtTile8x8Mono` for a mono 8x8 leaf) that read the forced partition chain, skip, kf luma mode, UV/filter-intra flags, the luma `readBlockCoeffs` tx-type symbol (and 8x8 U/V chroma for the 16x16 leaf), then assert CDF equality and full tile consumption. Four new tests use a 10-bit flat-512 source with a +480 corner impulse at (0,0) or a 240-amplitude 2D DCT-II (1,1) cosine bump:
  * `P3-7b: HBD keyframe 16x16 leaf luma runs intra TXT and selects IDTX for a corner impulse`: 16x16 4:2:0; expects the read-back luma tx type IDTX, reconY[0] > 900 and != 512.
  * `P3-7b: HBD keyframe 16x16 leaf luma keeps DCT_DCT on a smooth cosine residual`: expects DCT_DCT and at least one non-512 recon sample.
  * `P3-7b: HBD keyframe 8x8 leaf luma runs intra TXT and selects IDTX for a corner impulse`: 8x8 mono; expects IDTX, reconY[0] > 900 and != 512.
  * `P3-7b: HBD keyframe 8x8 leaf luma keeps DCT_DCT on a smooth cosine residual`: expects DCT_DCT and at least one non-512 recon sample.

TDD / RED / GREEN
- RED (`red_p3_7b_l6.log`, before the HBD TXT changes): 4 cases, 66 assertions, 2 passed / 2 failed, 64 passed / 2 failed - the two corner-impulse tests fail on tx type 0 vs 9; both smooth controls pass.
- GREEN (`green_p3_7b_l6.log`): `P3-7b:*` 4 cases, 66 assertions passed; full l6 suite 590/590 cases, 1,500,437 assertions (was 586/586, 1,500,371; +4 cases / +66 assertions), with no existing expectation moved.
- Mutation, HBD candidate list forced to DCT_DCT only (`kCand[5] = {0, 0, 0, 0, 0}` inside `chooseIntraLumaTxtHb`, `mut_p3_7b_txtoff_l6.log`): 4 cases, 2 passed / 2 failed, 66 assertions, 64 passed / 2 failed - exactly the two corner-impulse tests (tx type 0 vs 9); both smooth controls pass.
- Focused suites on the final code: l6 590/590 cases, 1,500,437 assertions (`l6_final_p3_7b.log`); l19 84/84, 187,244 (`l19_full_p3_7b.log`); l17 205/205, 167,885 (`l17_final_p3_7b.log`); l15 312/312, 31,611 (`l15_final_p3_7b.log`); `av1_cli_tests` 79/79, 958,161 (`cli_final_p3_7b.log`).
- Decoder validation (`probe_p3_7b.py`, `probe_p3_7b_run.log`; old = the P3-7a CLI `av1_gpu_cli_p3_7a.exe`, new = the P3-7b CLI `av1_gpu_cli_p3_7b.exe`; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 26/26 cases, PROBE_OK=True. 128x96 leaf16 corner impulse: `leaf16_imp_C420p10` 102 -> 74 B, frame-1 luma SSE 66,293 -> 361; `leaf16_imp_C420p12` 102 -> 74 B, SSE 1,011,742 -> 6,889; `leaf16_imp_C444p10` 101 -> 72 B; `leaf16_imp_C444p12` 103 -> 74 B; `leaf16_imp_C422p10` 102 -> 74 B; `leaf16_imp_C422p12` 102 -> 74 B; `leaf16_imp_Cmono10` 95 -> 66 B; `leaf16_imp_Cmono12` 95 -> 66 B. 72x72 leaf8 corner impulse: `leaf8_imp_C420p10` 92 -> 76 B, SSE 19,275 -> 361; `leaf8_imp_C420p12` 92 -> 76 B, SSE 296,102 -> 7,056; `leaf8_imp_C444p10` 90 -> 74 B; `leaf8_imp_C444p12` 92 -> 76 B; `leaf8_imp_C422p10` 92 -> 76 B; `leaf8_imp_C422p12` 92 -> 76 B; `leaf8_imp_Cmono10` 84 -> 69 B; `leaf8_imp_Cmono12` 84 -> 69 B. Multi-tile 2x1: `tile16_imp_C420p10_2x1` 114 -> 86 B, SSE 64,245 -> 361; `tile16_imp_C444p12_2x1` 115 -> 87 B, SSE 1,006,622 -> 6,889. Full filter chain: `full16_imp_C420p10` 116 -> 87 B, SSE 35,440 -> 105; `full16_imp_C444p12` 116 -> 88 B, SSE 531,927 -> 1,185. Controls unchanged (byte-identical to P3-7a): `leaf16_cos_C420p10` 77 B / SSE 75; `leaf8_cos_C420p10` 78 B / SSE 592; `ctrl128_imp_C420p10` 50 B / SSE 230,400; `ctrl128_imp_C444p10` 48 B / SSE 230,400; `ctrl128_imp_C422p12` 50 B / SSE 3,686,400; `ctrl_8bit_leaf16_C4208` 74 B / SSE 16.
- No committed artifact changed; `tools/conformance_matrix.ps1` re-run: PASS 72 / FAIL 0 / SKIP 0, `docs/conformance_matrix_2026-12-18.md` unchanged. Legacy probes (`probes_after_p3_7b_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK (logs `*_after_p3_7b.log`).
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 522.4 s (`size3_run_p3_7b.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 775.4 s (`size4_run_p3_7b.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 286.19 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1160.61 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_7b.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_7b.log`); `cite_check` 4324 total / 4291 resolved in-tree / 0 out-of-range / 33 unresolved.
- Evidence files: `build/n2_ref_probe/red_p3_7b_l6.log`, `green_p3_7b_l6.log`, `mut_p3_7b_txtoff_l6.log`, `l6_final_p3_7b.log`, `l19_full_p3_7b.log`, `l17_final_p3_7b.log`, `l15_final_p3_7b.log`, `cli_final_p3_7b.log`, `probe_p3_7b.py`, `probe_p3_7b_run.log`, `probes_after_p3_7b_run.log`, `size3_run_p3_7b.log`, `size4_run_p3_7b.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_7b.log`, `gate_out_p3_7b.txt`, `cite_check_p3_7b.log`; scratch content under `build/n2_ref_probe/p3_7b_cli_probe/`.

Limits: intra TXT runs on the 8-bit and HBD (10/12-bit) keyframe 16x16 and 8x8 lossy luma leaves (reduced_tx_set = 1, allintra ENC_MR txt_level 2; DTT4_IDTX: DCT_DCT, ADST_ADST, ADST_DCT, DCT_ADST, IDTX; single-tile and multi-tile, all-intra multi-frame). Keyframe 64x64 leaves (TX_64X64 DCTONLY, HBD included), keyframe chroma (UV_DC_PRED derives DCT_DCT) and the pinned legacy 64x64 path keep DCT_DCT. Keyframe intra mode search (DC_PRED is fixed on every leaf), non-reduced tx sets, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra luma mode search on the 8-bit keyframe 8x8 lossy leaves (P3-8a) (2026-12-31)

The keyframe grid walk fixed DC_PRED on every leaf through P3-7b. `encodeKeyframeGridLeaf8` now searches the 13 intra luma modes (DC_PRED, V_PRED, H_PRED, D45_PRED, D135_PRED, D113_PRED, D157_PRED, D203_PRED, D67_PRED, SMOOTH_PRED, SMOOTH_V_PRED, SMOOTH_H_PRED, PAETH_PRED) and the 7 angle deltas -3..+3 for the directional modes (V_PRED..D67_PRED; `writeKfLumaMode` emits the angle symbol for directional modes at BLOCK_8X8 and above). Each candidate builds the predictor from the reconstructed above/left edges and the decided neighbour modes (`intra::NeighborContext`), runs the P3-7a TXT search on the luma TU with `lumaMode = candidate` (so the tx-type rate row `intraTxTypeFacBits[set][sqr][mode]` and the tx-type symbol CDF row follow the candidate mode), and is scored with the reference-shaped luma RD cost `RDCOST(keyframe lambda, rate, reconstruction SSE << 4)` where `rate = me.yModeFacBits[topCtx][leftCtx][mode] + (directional ? me.angleDeltaFacBits[mode - V_PRED][delta + 3] : 0) + (mode == DC_PRED ? filterIntraCost8 : 0) + coeffBits`. `filterIntraCost8` is the symbol-0 cost of the default `filter_intra_cdfs[BLOCK_8X8]` (computed in `initKeyframeTxt`); the UV mode and its rate are identical for every luma mode and do not enter the luma choice. Ties keep the first candidate in mode/delta order (strict `<`).

- `src/l6_pipeline/pipeline.cpp`: `chooseIntraLumaTxt<B>` gains optional `lumaMode`, `coeffBitsOut` and `sseOut` arguments (the existing leaf16/leaf8 calls keep DC defaults); `chooseIntraLumaMode8` implements the 13-mode/7-delta search (predictor, residual, TXT search, RD cost) and returns the chosen mode, angle, tx type, qcoeff/dqcoeff/eob and predictor. `KeyframeGridCtx` gains `modeAbove[1024]`/`modeLeft[1024]` (per-mi decided modes, reset per tile) and `filterIntraCost8`; `initKeyframeTxt` computes the filter-intra flag cost. `encodeKeyframeGridLeaf8` (lossy 8-bit path) emits the chosen mode and angle via `writeKfLumaMode`, passes the mode to `writeUvMode` (UV CDF row), writes the filter-intra flag only when `filterIntraAllowed` is true for the chosen mode, passes the mode as the luma `writeBlockCoeffs` `intra_dir`, and reconstructs from the chosen predictor and TXT result. `encodeKeyframeGridLeaf64`/`encodeKeyframeGridLeaf16` read the actual neighbour modes for `intra::NeighborContext` and `getKfYModeCtx`, record DC_PRED in the mode arrays, and keep emitting DC_PRED. The 4:2:0/4:4:4/4:2:2 chroma paths stay UV_DC_PRED (their predictors use UV_DC_PRED contexts and the chroma recon is independent of the luma mode).
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`: the read-back oracle now decodes the luma mode and raw angle symbol (`readKfLumaMode`), maintains above/left mode arrays for `getKfYModeCtx`, passes the decoded mode to `readUvMode` and `readBlockCoeffs`, and reads the filter-intra flag only when the decoded mode allows it; `readBack` gains optional mode/angle output vectors. Two new tests:
  * `P3-8a: 8-bit keyframe 8x8 leaf luma mode search selects V_PRED for a vertical copy`: 72x72 mono; top-left 64x64 at 180, leaf (64,64) at 180, top neighbour (64,56) at 180 and left neighbour (56,64) at 60 (top-left 180), so V_PRED copies the true top edge while PAETH is pulled to the left edge and DC averages them. Expects modes[17] == V_PRED, angles[17] == 3 (raw symbol for delta 0) and modes[0] == DC_PRED.
  * `P3-8a: 8-bit keyframe 8x8 leaf luma mode search selects H_PRED for a horizontal copy`: same geometry with top neighbour 60 and left neighbour 180; expects modes[17] == H_PRED, angles[17] == 3 and modes[0] == DC_PRED.

TDD / RED / GREEN
- RED (`red_p3_8a_l6.log`, final test file against the P3-7b `pipeline.cpp`): 2 cases, 244 assertions, 240 passed / 4 failed - modes 0 vs V_PRED (1) and angle 0 vs 3, modes 0 vs H_PRED (2) and angle 0 vs 3; the leaf 0 DC checks pass.
- GREEN (`green_p3_8a_l6.log`): `P3-8a:*` 2 cases, 212 assertions passed; full l6 suite 592/592 cases, 1,500,318 assertions (was 590/590, 1,500,437; +2 cases; the read-back skips the filter-intra flag on non-DC 8x8 leaves and the P3-7a 72x72 patterns now take the searched mode), with the existing P3-7a/P3-7b expectations passing.
- Mutation, 8x8 mode loop restricted to DC_PRED (`mode <= DC_PRED` in `chooseIntraLumaMode8`, `mut_p3_8a_dconly_l6.log`): 2 cases, 0 passed / 2 failed, 244 assertions, 240 passed / 4 failed - exactly the two mode/angle checks (modes 0 vs V_PRED/H_PRED, angles 0 vs 3).
- Focused suites on the final code: l6 592/592 cases, 1,500,318 assertions (`l6_final_p3_8a.log`); l19 84/84, 187,244 (`l19_full_p3_8a.log`); l17 205/205, 167,885 (`l17_final_p3_8a.log`); l15 312/312, 31,611 (`l15_final_p3_8a.log`); `av1_cli_tests` 79/79, 958,161 (`cli_final_p3_8a.log`).
- Decoder validation (`probe_p3_8a.py`, `probe_p3_8a_run.log`; old = the P3-7b CLI `av1_gpu_cli_p3_7b.exe`, new = the P3-8a CLI `av1_gpu_cli_p3_8a.exe`; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 12/12 cases, PROBE_OK=True. 72x72 V/H patterns: `modeV_Cmono72` 98 -> 83 B, `modeH_Cmono72` 98 -> 83 B, `modeV_C420` 106 -> 92 B, `modeH_C420` 106 -> 92 B, `modeV_C444` 104 -> 90 B, `modeH_C422` 104 -> 90 B; reconstruction unchanged in all six (frame-1 luma SSE 0 both old and new). `cos_C420` 78 -> 78 B, mode changed (stream differs, recon unchanged, SSE 32). Controls byte-identical to P3-7b: `ctrl_leaf16_C420` 74 B, `ctrl_leaf16_C444` 72 B, `ctrl_128_C420` 50 B, `ctrl_128_C444` 48 B, `ctrl_hbd_leaf8_C420p10` 76 B (SSE 361).
- No committed artifact changed; `tools/conformance_matrix.ps1` re-run: PASS 72 / FAIL 0 / SKIP 0, `docs/conformance_matrix_2026-12-18.md` unchanged. Legacy probes (`probes_after_p3_8a_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK (logs `*_after_p3_8a.log`).
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 525.9 s (`size3_run_p3_8a.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 788.7 s (`size4_run_p3_8a.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 278.01 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1180.65 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8a.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8a.log`); `cite_check` 4324 total / 4291 resolved in-tree / 0 out-of-range / 33 unresolved.
- Evidence files: `build/n2_ref_probe/red_p3_8a_l6.log`, `green_p3_8a_l6.log`, `mut_p3_8a_dconly_l6.log`, `l6_final_p3_8a.log`, `l19_full_p3_8a.log`, `l17_final_p3_8a.log`, `l15_final_p3_8a.log`, `cli_final_p3_8a.log`, `probe_p3_8a.py`, `probe_p3_8a_run.log`, `probes_after_p3_8a_run.log`, `size3_run_p3_8a.log`, `size4_run_p3_8a.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_8a.log`, `gate_out_p3_8a.txt`, `cite_check_p3_8a.log`; scratch content under `build/n2_ref_probe/p3_8a_cli_probe/`.

Limits: intra luma mode search runs on the 8-bit keyframe 8x8 lossy leaves (13 modes + 7 angle deltas for directional modes; single-tile and multi-tile; geometries with dimension residues 8 or 24 mod 64). Keyframe 16x16 and 64x64 leaves and HBD keyframe leaves stay DC_PRED (HBD mode search and leaf16/leaf64 mode search remain open). Intra TXT runs on the 8-bit and HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves and on the four low-delay P leaves; keyframe 64x64 leaves, keyframe chroma (UV_DC_PRED, no CFL search) and the pinned legacy 64x64 path keep DCT_DCT only. Non-reduced tx sets, filter-intra/CFL search, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra luma mode search on the 8-bit keyframe 16x16 lossy leaves (P3-8b) (2026-12-31)

The P3-8a intra luma mode search covered only the 8x8 lossy leaves; `encodeKeyframeGridLeaf16` still fixed DC_PRED. It now runs the same search on its lossy luma TU, and the directional predictors of both leaves get the reference above-right/bottom-left reference pixels.

- `src/l6_pipeline/pipeline.cpp`: `IntraModeChoice8`/`chooseIntraLumaMode8` are generalized to `IntraModeChoice<B>`/`chooseIntraLumaMode<B>`; `chooseIntraLumaTxt<16>` is called with the candidate `lumaMode` (tx-type rate row and symbol CDF follow it); `KeyframeGridCtx` gains `filterIntraCost16` (symbol-0 cost of default `filter_intra_cdfs[BLOCK_16X16]` via `l16_rdo::getSyntaxRateFromCdf`) and `tileX1`/`tileY1` (single-tile W/H, multi-tile `ce[tc]`/`re[tr]`). `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` port the reference availability for `svt_aom_intra_has_top_right`/`svt_aom_intra_has_bottom_left` (intra_prediction.c:705-761, 967-1035) at sb_size 64, PARTITION_NONE, one BxB transform, row_off = col_off = 0, ss = 0: tile-relative top/left, the 16 rightmost-SB-column rule, the `has_tr_16x16`/`has_tr_8x8` and `has_bl_16x16`/`has_bl_8x8` tables indexed with the MAX_MIB_SIZE_LOG2 = 5 shift, and the leftmost-SB-column bottom-left rule. `encodeKeyframeGridLeaf16` (lossy) and `encodeKeyframeGridLeaf8` (lossy) gather the extra pixels into `above[B..]`/`left[B..]` and pass the counts to `buildIntraPredictors`; the P3-7a/P3-8a DC and V/H cases have zero such pixels, so their bytes are unchanged by the edge fix.
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`: the read-back oracle accepts a searched mode/angle on 16x16 leaves (the DC-only assertion remains for 64x64 leaves) and updates the above/left mode contexts over the leaf's mi span; two new tests:
  * `P3-8b: 8-bit keyframe 16x16 leaf luma mode search selects V_PRED for a vertical copy`: 128x96 4:2:0; top-left 64x64 at 180; leaf 2 (0,64)-(16,80) at 60; leaf 3 (16,64)-(32,80) at 180. Leaf 3's top edge is 180 and its left edge is leaf 2's reconstruction (~60), so V_PRED copies the true top edge while PAETH is pulled to the left edge; expects modes[0] == DC_PRED, modes[3] == V_PRED, angles[3] == 3.
  * `P3-8b: 8-bit keyframe 16x16 leaf luma mode search selects H_PRED for a horizontal copy`: same geometry with leaf 2 at 180, leaf 3 at 180 and a 60 stripe in row 63 cols 16..32 (so aboveLeft is ~180, the top edge is ~60 and the block/left edge is 180; PAETH and the vertical modes are wrong, H_PRED copies the left edge); expects modes[0] == DC_PRED, modes[3] == H_PRED, angles[3] == 3.

TDD / RED / GREEN
- RED (`red_p3_8b_l6.log`, final test file against the P3-8a `pipeline.cpp`): 2 cases failed, 4 failed assertions - modes[3] 0 vs V_PRED (1) and angles[3] 0 vs 3, modes[3] 0 vs H_PRED (2) and angles[3] 0 vs 3; the doctest filter run reported 8 cases, 469 assertions, 465 passed / 4 failed. The extended oracle left the 6 existing P3-7a/P3-8a leaf16/leaf8 cases green with the old bitstream.
- GREEN (`green_p3_8b_l6.log`): the same filter run reported 8 cases, 451 assertions passed; full l6 suite 594/594 cases, 1,500,186 assertions (was 592/592, 1,500,318; +2 cases; the read-back no longer asserts DC/angle 0 on 16x16 leaves and the P3-7a leaf16 patterns now take the searched mode with unchanged expectations).
- Edge-availability defect found by the decoder probe and fixed: the first `probe_p3_8b.py` run (before the helpers were wired) reported `grid176x144_C420` new_ok=False with enc/dec/aom rc 0 (old P3-8a ok): `--recon` vs FFmpeg/libdav1d and vs libaom differed in 2,610 luma bytes in frame 0 and 2,713 in frame 1, all in rows 128..143 (the 16x16 leaf row; chroma clean). The directional candidates were predicting with the above-right pixels treated as unavailable. After `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` and the extra-pixel gathering landed, the probe is 17/17 PROBE_OK.
- Mutation, mode loop restricted to DC_PRED (`mode <= DC_PRED` in `chooseIntraLumaMode`, `mut_p3_8b_dconly_l6.log`): 2 cases failed, 4 failed assertions of 469 (modes 0 vs V_PRED/H_PRED, angles 0 vs 3) - exactly the two P3-8b tests.
- Focused suites on the final code: l6 594/594 cases, 1,500,186 assertions (`l6_final_p3_8b.log`); l19 84/84, 187,244 (`l19_full_p3_8b.log`); l17 205/205, 167,885 (`l17_final_p3_8b.log`); l15 312/312, 31,611 (`l15_final_p3_8b.log`); `av1_cli_tests` 79/79 cases, 956,034 assertions (`cli_final_p3_8b.log`).
- Artifact re-baseline (`regen_p3_8b_artifacts.py`, `regen_p3_8b_artifacts.log`; old = P3-8a CLI `av1_gpu_cli_p3_8a.exe`, new = P3-8b CLI `av1_gpu_cli_p3_8b.exe`; fixture Y = (3c + 5r + 11) & 0xff, U = (7c + 3r + 29) & 0xff, V = 255 - U, C420, --qp 100; old reproduces the prior committed bytes exactly): `structural_keyframe_176x144.obu` 7309 -> 7120 B sha 68A90E3F... -> E2517E99...; `keyframe_176x144_recon.raw` sha C359C202... -> 5B5E33E6...; `structural_keyframe_1280x720.obu` 241198 -> 239449 B sha 5C2577C0... -> C77A983D...; `keyframe_1280x720_recon.raw` sha 3E28B1A0... -> 74209702....
- Decoder validation (`probe_p3_8b.py`, `probe_p3_8b_run.log`; 17 cases; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 17/17 PROBE_OK. 128x96 16x16-leaf V/H patterns: Cmono 87 -> 83 B / 195 -> 191 B, C420 95 -> 92 B / 203 -> 200 B, C444/C422 93/201 -> 90/198 B; 176x144 two-frame grid 14656 -> 14271 B, last-frame luma SSE 5,426,240 -> 5,425,680; P3-7a 128x96 impulse/cosine controls byte-identical (74/77 B; full filter chain 87 B; 2x1 tiles 86 B); controls byte-identical to P3-8a: 72x72 8x8-leaf mode patterns (C420 92 B, Cmono 83 B), 128x128 C420/C444 (50/48 B), HBD 72x72 leaf8 (76 B) and HBD 128x96 leaf16 (74 B).
- `tools/conformance_matrix.ps1` re-run: PASS 72 / FAIL 0 / SKIP 0; `docs/conformance_matrix_2026-12-18.md` refreshed (3 lines: the two re-baselined artifact rows and the header digest). Legacy probes (`probes_after_p3_8b_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK.
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 525.4 s (`size3_run_p3_8b.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 780.6 s (`size4_run_p3_8b.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 285.07 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1202.61 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8b.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8b.log`).
- Evidence files: `build/n2_ref_probe/red_p3_8b_l6.log`, `red_p3_8b_build.log`, `green_p3_8b_l6.log`, `mut_p3_8b_dconly_l6.log`, `l6_final_p3_8b.log`, `l19_full_p3_8b.log`, `l17_final_p3_8b.log`, `l15_final_p3_8b.log`, `cli_final_p3_8b.log`, `regen_p3_8b_artifacts.py`, `regen_p3_8b_artifacts.log`, `probe_p3_8b.py`, `probe_p3_8b_run.log`, `probes_after_p3_8b_run.log`, `probe_ldp_gm_hbd_after_p3_8b.log`, `probe_ldp_gm_444_after_p3_8b.log`, `probe_ldp_gm_after_p3_8b.log`, `probe_ldp_gm_rest_after_p3_8b.log`, `size3_run_p3_8b.log`, `size4_run_p3_8b.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_8b.log`, `gate_out_p3_8b.txt`, `cite_check_p3_8b_clean.log`, `conformance_matrix_p3_8b.log`.

Limits: intra luma mode search runs on the 8-bit keyframe 16x16 and 8x8 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability; single-tile and multi-tile; geometries with 16x16 leaves at dimension residues 16 or 48 mod 64 and 8x8 leaves at residues 8 or 24 mod 64). Keyframe 64x64 leaves and HBD keyframe leaves stay DC_PRED (HBD mode search and leaf64 mode search remain open); lossless leaves stay DC_PRED. Intra TXT runs on the 8-bit and HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves and on the four low-delay P leaves; keyframe 64x64 leaves, keyframe chroma (UV_DC_PRED, no CFL search) and the pinned legacy 64x64 path keep DCT_DCT only. Non-reduced tx sets, filter-intra/CFL search, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra luma mode search on the HBD (10/12-bit) keyframe 8x8 lossy leaves (P3-8c) (2026-12-31)

The P3-8a/P3-8b search covered the 8-bit keyframe 16x16/8x8 leaves; the HBD keyframe grid walk kept DC_PRED on its 8x8 leaves. It now runs the same search on the HBD chain, reusing the reference edge-availability helpers.

- `src/l6_pipeline/pipeline.cpp`: `chooseIntraLumaTxtHb<B>` gains optional `lumaMode`, `coeffBitsOut` and `sseOut` (the tx-type rate row `intraTxTypeFacBits[set][sqr][lumaMode]` and `tc.lumaMode` follow the candidate; leaf16/leaf64 keep the DC default). New `IntraModeChoiceHb<B>`/`chooseIntraLumaModeHb<B>` mirror the 8-bit search on the HBD chain: HBD predictor via `intra::buildIntraPredictorsHigh`, HBD TXT search, RD cost `RDCOST(HBD keyframe full lambda, me.yModeFacBits + me.angleDeltaFacBits + filterIntraCost8 (DC only) + coefficient/tx-type bits, SSE << 4)`. `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` now take explicit tile bounds so the HBD walker can use them at single-tile bounds (0, 0, width, height). `encodeFrameKeyframeGridHbd10Q` gains per-mi `modeAbove`/`modeLeft` (reset to DC at frame start) and `filterIntraCost8` from the default `filter_intra_cdfs[BLOCK_8X8]`; its leaf64/leaf16 read the actual neighbour modes for `getKfYModeCtx` and their predictor context and record DC_PRED; its leaf8 lossless path emits DC_PRED as before; its leaf8 lossy path runs the search and emits/reconstructs the chosen mode/angle (mode symbol, angle-delta symbol, UV mode CDF row with the luma mode, conditional filter-intra flag, luma tx-type CDF row via `intra_dir`, `invTxfm2dAddHb` reconstruction).
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp`: new full-tile read-back oracle `readHbdModeTile72Mono` walks the forced tree of a 72x72 monochrome HBD tile (all 18 leaves), decodes modes/angles, maintains above/left mode contexts, reads the filter-intra flag only when allowed, passes the decoded mode into `readBlockCoeffs`, records tx types and checks full CDF equality. Two new tests:
  * `P3-8c: HBD keyframe 8x8 leaf luma mode search selects V_PRED for a vertical copy`: 72x72 10-bit mono; top-left 64x64 and leaf 17 (64,64) at 720; top neighbour strip (rows 56..64, cols 64..72) at 720 and left strip (rows 64..72, cols 56..64) at 240; expects modes[0] == DC_PRED, modes[17] == V_PRED, angles[17] == 3.
  * `P3-8c: HBD keyframe 8x8 leaf luma mode search selects H_PRED for a horizontal copy`: top strip 240, left strip 720; expects modes[0] == DC_PRED, modes[17] == H_PRED, angles[17] == 3.
  * The two P3-7b full-frame 8x8 TXT tests (impulse -> IDTX, cosine -> DCT_DCT) moved onto the same 72x72 tile oracle: with no neighbours a full-frame 8x8 leaf now legitimately picks SMOOTH_PRED (no filter-intra flag cost) over DC, and the cosine residual under SMOOTH_PRED selected IDTX; the 72x72 leaf at (64,0) keeps the original IDTX/DCT_DCT expectations with the searched mode.

TDD / RED / GREEN
- RED (`red_p3_8c_l6.log`, final test file against the P3-8b `pipeline.cpp`): 2 cases, 162 assertions, 158 passed / 4 failed - modes[17] 0 vs V_PRED (1) and angles[17] 0 vs 3, modes[17] 0 vs H_PRED (2) and angles[17] 0 vs 3; the P3-7b tests passed with the new oracle.
- GREEN (`green_p3_8c_l6.log`): `*P3-8c*` 2 cases, 130 assertions passed; `*P3-7b*,*P3-8c*` 6 cases, 290 assertions; full l6 suite 596/596 cases, 1,500,410 assertions (was 594/594, 1,500,186; +2 cases).
- Mutation, HBD mode loop restricted to DC_PRED (`mode <= DC_PRED` in `chooseIntraLumaModeHb`, `mut_p3_8c_hbddconly_l6.log`): 2 cases failed, 4 failed assertions of 162 - exactly the two P3-8c tests; the 8-bit search and the P3-7b tests are untouched.
- Focused suites on the final code: l6 596/596 cases, 1,500,410 assertions (`l6_final_p3_8c.log`); l19 84/84, 187,244 (`l19_full_p3_8c.log`); l17 205/205, 167,885 (`l17_final_p3_8c.log`); l15 312/312, 31,611 (`l15_final_p3_8c.log`); `av1_cli_tests` 79/79 cases, 956,034 assertions (`cli_final_p3_8c.log`).
- Decoder validation (`probe_p3_8c.py`, `probe_p3_8c_run.log`; old = P3-8b CLI `av1_gpu_cli_p3_8b.exe`, new = P3-8c CLI `av1_gpu_cli_p3_8c.exe`; 14 cases; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 14/14 PROBE_OK. HBD 72x72 V/H patterns: C420p10 106 -> 92 B (last-frame luma SSE 1,472 -> 1,152), Cmono10 98 -> 83 B (SSE 1,472 -> 1,152); HBD 88x72 two-frame grid 1,328 -> 1,284 B (SSE 1,231,181 -> 1,212,903); HBD 72x72 impulse/cosine controls change mode with unchanged SSE (76 -> 77 B, 78 -> 78 B, full filter chain 89 -> 89 B); HBD 128x96 leaf16 impulse/cosine 74/77 B, HBD 128x128 50 B, HBD 176x144 5,321 B, 8-bit 72x72 mode pattern 92 B and 8-bit 128x128 50 B all byte-identical to P3-8b.
- No committed artifact changed; `tools/conformance_matrix.ps1` re-run: PASS 72 / FAIL 0 / SKIP 0 and `docs/conformance_matrix_2026-12-18.md` unchanged. Legacy probes (`probes_after_p3_8c_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK.
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 515.5 s (`size3_run_p3_8c.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 767.9 s (`size4_run_p3_8c.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 288.19 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1201.99 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8c.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8c.log`).
- Evidence files: `build/n2_ref_probe/red_p3_8c_l6.log`, `red_p3_8c_build.log`, `green_p3_8c_l6.log`, `mut_p3_8c_hbddconly_l6.log`, `l6_final_p3_8c.log`, `l19_full_p3_8c.log`, `l17_final_p3_8c.log`, `l15_final_p3_8c.log`, `cli_final_p3_8c.log`, `probe_p3_8c.py`, `probe_p3_8c_run.log`, `probes_after_p3_8c_run.log`, `probe_ldp_gm_hbd_after_p3_8c.log`, `probe_ldp_gm_444_after_p3_8c.log`, `probe_ldp_gm_after_p3_8c.log`, `probe_ldp_gm_rest_after_p3_8c.log`, `size3_run_p3_8c.log`, `size4_run_p3_8c.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_8c.log`, `gate_out_p3_8c.txt`, `cite_check_p3_8c_clean.log`, `conformance_matrix_p3_8c.log`.

Limits: intra luma mode search runs on the 8-bit keyframe 16x16/8x8 lossy leaves and the HBD (10/12-bit) keyframe 8x8 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability; 8-bit single-tile and multi-tile, HBD single-tile). Keyframe 64x64 leaves and HBD keyframe 16x16 leaves stay DC_PRED (HBD 16x16 and leaf64 mode search remain open); lossless leaves stay DC_PRED. Intra TXT runs on the 8-bit and HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves and on the four low-delay P leaves; keyframe 64x64 leaves, keyframe chroma (UV_DC_PRED, no CFL search) and the pinned legacy 64x64 path keep DCT_DCT only. Non-reduced tx sets, filter-intra/CFL search, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra luma mode search on the HBD (10/12-bit) keyframe 16x16 lossy leaves (P3-8d) (2026-12-31)

The P3-8c search covered the HBD keyframe 8x8 lossy leaves; the HBD keyframe grid walk kept DC_PRED on its 16x16 leaves. It now runs the same search on them, reusing the templated P3-8c helper at B = 16.

- `src/l6_pipeline/pipeline.cpp`: `encodeFrameKeyframeGridHbd10Q` gains `filterIntraCost16` (flag-0 cost from the frame-start default `filter_intra_cdfs[BLOCK_16X16]`, next to `filterIntraCost8`). Its leaf16 keeps the lossless path verbatim (fixed DC_PRED + filter-intra flag + 4x4 WHT) and its lossy luma path now runs `chooseIntraLumaModeHb<16>` when `qindex > 0 && txtTables` (otherwise the previous fixed DC predictor + DCT_DCT TX_16X16 fallback), records the chosen mode over the 4x4 mi span in `modeAbove`/`modeLeft`, and emits `writeKfLumaMode(BLOCK_16X16, mode, topCtx, leftCtx, angle)`, `writeUvMode(..., cflAllowed=1, luma_mode, UV_DC_PRED)`, the filter-intra flag only when `filterIntraAllowed(1, BLOCK_16X16, 0, mode)`, luma `writeBlockCoeffs(..., scan16, TX_16X16, BLOCK_16X16, eob, miRow, miCol, 1, mode, COMPONENT_LUMA, txType, qindex, 0, lumaMiCols, lumaMiRows)`, and reconstructs the chosen predictor with `invTxfm2dAddHb(dq, blk, 16, TX_16X16, txType, bd)`. No new helper was needed: `IntraModeChoiceHb<16>`/`chooseIntraLumaModeHb<16>` and `chooseIntraLumaTxtHb<16>` were already templated on B; the HBD walk is single-tile (bounds 0, 0, width, height).
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp`: the P3-8c full-tile oracle is generalized from `readHbdModeTile72Mono` to `readHbdModeTileMono(const TxtRun& r, int expectedLeaves)` (forced tree derived from `r.W x r.H`, per-tile mi dims `r.W / 4` x `r.H / 4` passed to `readBlockCoeffs`; the 72x72 tests call it with 18 leaves), and a new `modeTile80(bool vertical)` fixture builds an 80x80 10-bit monochrome source whose forced tree has leaf 0 = 64x64 at (0,0), leaves 1..4 = the x=64 16x16 column (64,0)..(64,48), leaves 5..8 = the y=64 16x16 row (0,64)..(48,64) and leaf 9 = the 16x16 at (64,64). Top-left 64x64 and leaf 9 are 720; the 16x16 block above the target (rows 48..64, cols 64..80) and the 16x16 block to its left (rows 64..80, cols 48..64) are the strips: V sets above=720, left=240; H sets above=240, left=720; aboveLeft (63,63) stays 720. Two new tests:
  * `P3-8d: HBD keyframe 16x16 leaf luma mode search selects V_PRED for a vertical copy`: expects modes[0] == DC_PRED, modes[9] == V_PRED, angles[9] == 3.
  * `P3-8d: HBD keyframe 16x16 leaf luma mode search selects H_PRED for a horizontal copy`: expects modes[0] == DC_PRED, modes[9] == H_PRED, angles[9] == 3.
  * The P3-7b 16x16 4:2:0 TXT tests (`readTxtTile16x16`, fixed DC read-back) still pass unchanged: for those 16x16 frames (no neighbours / flat 512 edges) the search still selects DC for the impulse and cosine residuals, so IDTX / DCT_DCT and every read-back assertion are unchanged.

TDD / RED / GREEN
- RED (`red_p3_8d_l6.log`, generalized test file against the P3-8c `pipeline.cpp`): 2 cases, 96 assertions, 92 passed / 4 failed - modes[9] 0 vs V_PRED (1) and angles[9] 0 vs 3, modes[9] 0 vs H_PRED (2) and angles[9] 0 vs 3; the forced-tree read-back of the 80x80 tile is otherwise fully in sync (partition/mode/coeff contexts, CDF equality). (The first oracle draft hardcoded 18x18 mi dims and desynced on 80x80; it now uses r.W/4 x r.H/4.)
- GREEN (`green_p3_8d_l6.log`): `*P3-8d*` 2 cases, 84 assertions passed; `*P3-7b*,*P3-8c*,*P3-8d*` 8 cases, 374 assertions; full l6 suite 598/598 cases, 1,500,494 assertions (was 596/596, 1,500,410; +2 cases).
- Mutation, HBD mode loop restricted to DC_PRED (`mode <= DC_PRED` in `chooseIntraLumaModeHb`, `mut_p3_8d_hbddconly_l6.log`): `*P3-7b*,*P3-8c*,*P3-8d*` 8 cases, 4 passed / 4 failed, 451 assertions, 443 / 8 - exactly the four mode-search tests (two P3-8c + two P3-8d); the P3-7b tests are untouched. After restoring, the rebuilt binary was re-verified green (the first restore build was skipped because Copy-Item preserved an older mtime; `pipeline.cpp` was touched and rebuilt, SHA verified as `FBD74E065C257F57602A5A3662619B5FAD5DCDBE3A2DF6229B674D48CC0E1630`).
- Focused suites on the final code: l6 598/598 cases, 1,500,494 assertions (`l6_final_p3_8d.log`); l19 84/84, 187,244 (`l19_full_p3_8d.log`); l17 205/205, 167,885 (`l17_final_p3_8d.log`); l15 312/312, 31,611 (`l15_final_p3_8d.log`); `av1_cli_tests` 79/79 cases, 956,034 assertions (`cli_final_p3_8d.log`).
- Decoder validation (`probe_p3_8d.py`, `probe_p3_8d_run.log`; old = P3-8c CLI `av1_gpu_cli_p3_8c.exe`, new = P3-8d CLI `av1_gpu_cli_p3_8d.exe`; 19 cases; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 19/19 PROBE_OK. HBD 80x80 16x16-leaf V/H patterns: C420p10 88 -> 79 B (last-frame luma SSE 3,840 -> 2,560), Cmono10 82 -> 72 B (SSE 3,840 -> 2,560), C444p10 86 -> 78 B (V), C422p10 88 -> 80 B (H); HBD grids 80x80 1,425 -> 1,290 B (SSE 1,275,079 -> 1,180,702), 128x96 2,713 -> 2,468 B (SSE 2,739,437 -> 2,548,026), 176x144 5,321 -> 5,144 B (SSE 6,844,158 -> 6,770,142), 88x72 1,284 -> 1,208 B (SSE 1,212,903 -> 1,156,248). Controls byte-identical to P3-8c: HBD 128x128 50 B, HBD 64x64 44 B, HBD 72x72 8x8 mode V 92 B / mono H 83 B, HBD 72x72 8x8 grid 1,031 B, HBD 128x96 16x16 impulse/cosine 74/77 B, 8-bit 72x72 mode 92 B, 8-bit 128x128 50 B. (88x72 holds 16x16 leaves in its x=64..80 column and 8x8 leaves in its x=80..88 column, so it moves under both P3-8c and P3-8d; 72x72 is the pure-8x8 control.)
- No committed artifact changed; `tools/conformance_matrix.ps1` re-run: PASS 72 / FAIL 0 / SKIP 0 and `docs/conformance_matrix_2026-12-18.md` unchanged. Legacy probes (`probes_after_p3_8d_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK.
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 514.2 s (`size3_run_p3_8d.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 767.7 s (`size4_run_p3_8d.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 288.02 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1218.68 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8d.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8d.log`).
- Evidence files: `build/n2_ref_probe/red_p3_8d_l6.log`, `red_p3_8d_build.log`, `green_p3_8d_l6.log`, `mut_p3_8d_hbddconly_l6.log`, `l6_final_p3_8d.log`, `l19_full_p3_8d.log`, `l17_final_p3_8d.log`, `l15_final_p3_8d.log`, `cli_final_p3_8d.log`, `probe_p3_8d.py`, `probe_p3_8d_run.log`, `probes_after_p3_8d_run.log`, `probe_ldp_gm_hbd_after_p3_8d.log`, `probe_ldp_gm_444_after_p3_8d.log`, `probe_ldp_gm_after_p3_8d.log`, `probe_ldp_gm_rest_after_p3_8d.log`, `size3_run_p3_8d.log`, `size4_run_p3_8d.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_8d.log`, `gate_out_p3_8d.txt`, `cite_check_p3_8d_clean.log`, `conformance_matrix_p3_8d.log`.

Limits: intra luma mode search runs on the 8-bit keyframe 16x16/8x8 lossy leaves and the HBD (10/12-bit) keyframe 16x16/8x8 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability; 8-bit single-tile and multi-tile, HBD single-tile). Keyframe 64x64 leaves (8-bit and HBD) and lossless leaves stay DC_PRED. Intra TXT runs on the 8-bit and HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves and on the four low-delay P leaves; keyframe 64x64 leaves, keyframe chroma (UV_DC_PRED, no CFL search) and the pinned legacy 64x64 path keep DCT_DCT only. Non-reduced tx sets, filter-intra/CFL search, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra luma mode search on the HBD (10/12-bit) keyframe 64x64 lossy leaves (P3-8e) (2026-12-31)

The P3-8c/P3-8d search covered the HBD keyframe 8x8 and 16x16 lossy leaves; the HBD keyframe grid walk kept DC_PRED on its 64x64 leaves. It now searches the 13 luma modes there too. This is the first mode-search slice that re-baselines a committed artifact: the only committed HBD artifact is the 128x128 4:2:0 10-bit q100 keyframe, whose four leaves are all 64x64.

- `src/l6_pipeline/pipeline.cpp`: new `IntraModeChoiceHb64` and `chooseIntraLumaModeHb64` (placed before the lossless 4x4 WHT TU helper). The P3-8c/P3-8d helper is templated on B but is TX_8X8/TX_16X16-specific (it runs `chooseIntraLumaTxtHb<B>` and the filter-intra estimate), so the 64x64 search is explicit. At BLOCK_64X64: the luma transform is the single `TX_64X64` DCT_DCT (`getExtTxTypes(TX_64X64, 0, 1) == 1` -> no tx-type symbol and no TXT search; the reduced tx set maps to DCT_DCT only), filter-intra is not allowed (`filterIntraAllowedBsize(BLOCK_64X64)` is false: `blockSizeWide/High <= 32`; so no filter-intra flag and no filter-intra cost), bottom-left reference pixels are never available (sb 64: `svt_aom_intra_has_bottom_left` row_off 0 / blk_col_in_sb 0 falls out of the sb_height_unit bound), and above-right reference pixels are available only when the leaf is not on the tile's top row and has pixels to its right inside the tile (`svt_aom_intra_has_top_right` at sb 64: row_off 0, blk_row_in_sb 0 -> `have_top && right_available`; the leaf computes `nTopRight = (hasTop && (px + 64) < width) ? min(64, width - px - 64) : 0`).
- Per candidate (`chooseIntraLumaModeHb64`): the 13 luma modes DC_PRED..PAETH_PRED with the 7 angle deltas -3..+3 for the directional modes V_PRED..D67_PRED. The neighbour buffers are `above[128]` (up to vw + topRightPx = 128 pixels) and `left[64]`, gathered from the reconstructed luma plane plus `aboveLeft`. `intra::buildIntraPredictorsHigh(pred, 64, mode, delta, 64, 64, aboveLeft, above, hasTop ? vw : 0, topRightPx, left, hasLeft ? vh : 0, 0, nctx, -1, false, bd)` builds the 64x64 HBD predictor; partial-edge leaves (vw/vh 33..63) pass `nTopPx = hasTop ? vw : 0`, `nLeftPx = hasLeft ? vh : 0`, `topRightPx = 0`. The residual is formed over the visible vw x vh region only; `highbdFwdTxfmHb` with `TxfmParamHb{TX_64X64, DCT_DCT, bd, isHbd = 1}` produces a 64x64 coefficient block; its top-left 32x32 is compacted in raster order into `coeffTok[1024]` (`coeffTok[r * 32 + c] = coeff64[r * 64 + c]`), quantized by `quantizeFpHb(coeffTok, qt, scan32, 1024, 2, qc, dq, &eob)` (raster qc, eob as scan index), and the reconstruction SSE is computed by expanding `dq` back into a 64x64 block and running `invTxfm2dAddHb64x64(dq64, blk, 64, blk, 64, DCT_DCT, bd)` over the visible vw x vh region; when eob == 0 the SSE is predictor-vs-source.
- Rate: `l16_rdo::txbEstimateCoeffBits` with a `TxbEstimateCtx` copied from the `chooseIntraLumaTxtHb` pattern (me, mdsSubresStep = 0, mdsFastCoeffEstLevel = 1, levelsBuf, coeffContexts, lumaMode = mode, filterIntraMode = 5, isInter = false, reducedTxSet = true, zero skip/DC contexts, allowUpdateCdf = 0, fc = fcSyntax = nullptr), `bufs.yBuffer = (uint8*)qc`, `tin.txSize = entropy::TX_64X64`, `tin.txType = 0`, component luma. The total rate is `me.yModeFacBits[topCtx][leftCtx][mode] + tout.y` plus `me.angleDeltaFacBits[mode - V_PRED][delta + 3]` for the directional modes (no filter-intra cost, no TXT/tx-type symbol); cost = `RDCOST(txtLambda, rate, sse << 4)` with the HBD keyframe full lambda; ties keep the first candidate (strict `<`).
- `encodeFrameKeyframeGridHbd10Q`'s `leaf64` is restructured: the lossless branch is kept verbatim (DC_PRED over the 16x16 mi, UV mode row with cflAllowed = 0, lossless luma and chroma, return). The lossy branch computes `nTopRight`, runs `chooseIntraLumaModeHb64` when `qindex > 0 && txtTables` (otherwise the previous fixed DC predictor + TX_64X64 DCT_DCT fallback fills the same choice struct), records `choice.mode` over the 16x16 mi in `modeAbove`/`modeLeft`, and emits `writeKfLumaMode(BLOCK_64X64, mode, topCtx, leftCtx, angle)`, `writeUvMode(..., cflAllowed = 0, luma_mode, UV_DC_PRED)`, luma `writeBlockCoeffs(..., scan32, TX_64X64, BLOCK_64X64, eob, miRow, miCol, 1, mode, COMPONENT_LUMA, DCT_DCT, qindex, 0, lumaMiCols, lumaMiRows)`; the reconstruction copies `choice.pred` and applies `invTxfm2dAddHb64x64` on the expanded dq, writing the visible vw x vh pixels to the luma plane. The chroma block after luma is unchanged (UV_DC_PRED for 64x64 leaves).
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp`: new `modeTile128(bool vertical)` fixture (128x128 10-bit monochrome, base 512): leaf 0 (0,0) = 720; the 64x64 leaves above and left of the target, (64,0) and (0,64), carry the strips - V: above = 720, left = 240; H: above = 240, left = 720; the target leaf 3 (64,64) = 720; aboveLeft (63,63) stays 720 from leaf 0, so DC/PAETH are pulled to the wrong edge while V_PRED/H_PRED copies the true edge. Two new tests:
  * `P3-8e: HBD keyframe 64x64 leaf luma mode search selects V_PRED for a vertical copy`: `readHbdModeTileMono(r, 4)` expects modes[0] == DC_PRED, modes[3] == V_PRED and angles[3] == 3.
  * `P3-8e: HBD keyframe 64x64 leaf luma mode search selects H_PRED for a horizontal copy`: expects modes[0] == DC_PRED, modes[3] == H_PRED and angles[3] == 3.
  * The existing `readHbdModeTileMono(r, leaves)` oracle already derives the 4-leaf forced tree from r.W = r.H = 128 (mi dims r.W/4 x r.H/4 = 32 x 32) and reads the TX_64X64 block coefficients, so it is used unchanged.

TDD / RED / GREEN
- RED (`red_p3_8e_l6.log`, new test file against the P3-8d `pipeline.cpp`): 2 cases, 38 assertions, 34 passed / 4 failed - modes[3] 0 vs V_PRED (1) and angles[3] 0 vs 3, modes[3] 0 vs H_PRED (2) and angles[3] 0 vs 3; the forced-tree read-back of the 128x128 tile is otherwise fully in sync.
- GREEN (`green_p3_8e_l6.log`): `*P3-8e*` 2 cases, 38 assertions passed; after re-baselining the artifact, `*P3-7b*,*P3-8c*,*P3-8d*,*P3-8e*,*P4-10*` 15 cases / 212,464 assertions (`hbd_after_p38e_rebase.log`).
- Artifact re-baseline (`regen_p3_8e_artifacts.py`, `regen_p3_8e_artifacts.log`): the matrix fixture `hbd_128x128_10bit.y4m` (49,200 B, sha `38CD3FD61CAD2FAF87A3485EEC2F38778AB801A60C9B64D58CF76E1A1B5A1D4C`, Y = (c*7 + r*11 + 64) & 1023, U = (c*13 + r*5 + 200) & 1023, V = 1023 - U) reproduces the committed pre-change OBU and recon raw exactly with the P3-8d CLI (`old_cli_matches_committed_obu=True old_cli_matches_committed_raw=True`). New: `structural_keyframe_10bit_128.obu` 2,973 B sha `CD76FB7DA5B7BF64CFD4D2F86143B974D620D494BE404E53C27191F91E89283D` -> 2,898 B sha `D57C0BA453742B75D47B4DB1244239D985A72342BD07AB2068C53968937DFB15`; `keyframe_10bit_128_recon.raw` 49,152 B sha `56A84FFBE89E7F8501A4CF9E6B81F8D4EAB4E4FD421E751672A1E605187A8B90` -> `F454D8818B32AF8B18578819D6C41985C08D7E2B822EDA5E6D435869A221595C`.
- Mutation, HBD 64x64 candidate loop restricted to DC_PRED (`mode <= DC_PRED` in `chooseIntraLumaModeHb64`, `mut_p3_8e_dc64_l6.log`): `*P3-7b*,*P3-8c*,*P3-8d*,*P3-8e*,*P4-10*` 15 cases, 12 passed / 3 failed, 212,539 assertions, 200,845 / 11,694 - the two P3-8e tests plus the artifact recon comparison; P3-7b, P3-8c and P3-8d stay green. After restoring, the rebuilt pipeline SHA was re-verified as `D8D1A0CC630DE26E21D898D219ED8B9F56FC0A9E8AB6194C2912A60BA1059FFB` and the full l6 suite re-run.
- Full l6 (`l6_final_p3_8e.log`): 600/600 cases, 1,500,457 assertions (was 598/598, 1,500,494; +2 cases / +38 assertions; the artifact test's tile-byte equality loop contributes 75 fewer assertions because the tile shrank 2,973 -> 2,898 B). Focused suites: l19 84/84, 187,244 (`l19_full_p3_8e.log`); l17 205/205, 167,885 (`l17_final_p3_8e.log`); l15 312/312, 31,611 (`l15_final_p3_8e.log`); `av1_cli_tests` 79/79 cases, 955,958 assertions (`cli_final_p3_8e.log`; was 956,034: the P4-8 ABI and P4-10 CLI artifact byte loops each shorten by 75 with the 2,898 B tile, while the P4-12g CBR byte loops grow by 72 (10-bit 128x128 q16 stream 6,654 -> 6,726 B) and 2 (12-bit 64x64 q16 203 -> 205 B), net -76).
- Decoder validation (`probe_p3_8e.py`, `probe_p3_8e_run.log`; old = P3-8d CLI `av1_gpu_cli_p3_8d.exe`, new = P3-8e CLI `av1_gpu_cli_p3_8e.exe`; 24 cases; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): 24/24 PROBE_OK. HBD 128x128 64x64-leaf V/H patterns: C420p10 59 -> 57 B, Cmono10 57 -> 55 B (V) / 57 -> 54 B (H), C444p10 57 -> 55 B (V), C422p10 59 -> 57 B (H); last-frame luma SSE 20,480 -> 16,384 for all six. HBD grids with 64x64 leaves: 128x128 3,003 -> 2,867 B (SSE 4,537,619 -> 4,482,658), 128x64 1,512 -> 1,423 B (SSE 2,249,653 -> 2,212,062), 192x128 4,542 -> 4,285 B (SSE 6,957,381 -> 6,879,908), 176x144 5,144 -> 4,862 B (SSE 6,770,142 -> 6,643,324), 64x176 2,281 -> 2,302 B (SSE 3,194,660 -> 3,149,314), 128x96 2,468 -> 2,384 B (SSE 2,548,026 -> 2,519,758), 80x80 1,290 B (SSE 1,180,702 -> 1,175,700), 72x72 1,031 -> 1,034 B (SSE 1,116,104 -> 1,109,509); 12-bit 4:2:0 128x128 grid 8,658 -> 8,508 B (SSE 961,596,283 -> 958,100,106) and 12-bit 64x64-leaf V pattern 59 -> 61 B (SSE 1,904,640 -> 1,402,415). Controls byte-identical: HBD 128x128 lossless (20,210 B), HBD 32x32 grid (151 B), HBD 128x128 flat+impulse (50 B) and cosine bump (55 B), HBD 72x72 8x8 V pattern (92 B), HBD 80x80 16x16 V pattern (79 B), 8-bit 72x72 mode V (92 B) and 8-bit 128x128 (50 B). (176x144 holds partial 48x64 leaves at x=128; 64x176 holds partial 64x48 leaves at y=128; 128x64/72x72/80x80/128x96 exercise top-only/left-only and no-neighbour 64x64 leaves: the search may change the recorded leaf mode and neighbour mode contexts even where the leaf's predictor ties on flat edges, which is why 72x72 and 80x80 also move.)
- Conformance matrix re-run: PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8e.log`); `docs/conformance_matrix_2026-12-18.md` is regenerated by the matrix script and updated in the same commit: A-29 and B-31/B-32 record the 2,898 B artifact and the P4-10a note says 2,898 B / 64x64-leaf intra mode search walk. Legacy probes (`probes_after_p3_8e_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK.
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 586.0 s (`size3_run_p3_8e.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 873.8 s (`size4_run_p3_8e.log`); cumulative 16,200 cases, 0 failures.
- Full Release CTest 25/25 in 300.79 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 1509.28 s (`ctest_asan_gm17.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8e.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8e.log`).
- Evidence files: `build/n2_ref_probe/red_p3_8e_build.log`, `red_p3_8e_l6.log`, `green_p3_8e_build.log`, `green_p3_8e_l6.log`, `patch_hbd_p38e.py`, `pipeline_p38e_current.cpp`, `pipeline_p38e_mut_dc64.cpp`, `mut_p3_8e_build.log`, `mut_p3_8e_dc64_l6.log`, `regen_p3_8e_artifacts.py`, `regen_p3_8e_artifacts.log`, `p3_8e_artifacts/hbd_128x128_10bit.y4m`, `hbd_after_p38e.log`, `hbd_after_p38e_rebase.log`, `l6_final_p3_8e.log`, `l19_full_p3_8e.log`, `l17_final_p3_8e.log`, `l15_final_p3_8e.log`, `cli_final_p3_8e.log`, `probe_p3_8e.py`, `probe_p3_8e_run.log`, `probes_after_p3_8e_run.log`, `probe_ldp_gm_hbd_after_p3_8e.log`, `probe_ldp_gm_444_after_p3_8e.log`, `probe_ldp_gm_after_p3_8e.log`, `probe_ldp_gm_rest_after_p3_8e.log`, `size3_run_p3_8e.log`, `size4_run_p3_8e.log`, `ctest_release_gm17.log`, `ctest_asan_gm17.log`, `fate_after_p3_8e.log`, `gate_out_p3_8e.txt`, `cite_check_p3_8e_clean.log`, `conformance_matrix_p3_8e.log`.

Limits: intra luma mode search runs on the 8-bit keyframe 16x16/8x8 lossy leaves and the HBD (10/12-bit) keyframe 16x16/8x8/64x64 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability; 8-bit single-tile and multi-tile, HBD single-tile). 8-bit keyframe 64x64 leaves and all lossless leaves stay DC_PRED. Intra TXT runs on the 8-bit and HBD (10/12-bit) keyframe 16x16/8x8 lossy luma leaves and on the four low-delay P leaves; keyframe 64x64 leaves (TX_64X64 DCTONLY), keyframe chroma (UV_DC_PRED, no CFL search) and the pinned legacy 64x64 path keep DCT_DCT only. Non-reduced tx sets, the remaining 8-bit keyframe 64x64 mode search, filter-intra/CFL search, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Intra luma mode search on the 8-bit keyframe 64x64 lossy leaves (P3-8f) (2027-01-01)

The P3-8a/P3-8b search covered the 8-bit keyframe 8x8 and 16x16 lossy leaves and P3-8c/P3-8d/P3-8e covered the HBD (10/12-bit) 8x8, 16x16 and 64x64 leaves; the 8-bit keyframe grid walk still kept DC_PRED on its 64x64 leaves. It now searches the 13 luma modes there too, which completes keyframe luma mode search on every keyframe luma leaf size. This slice re-baselines nine committed 8-bit OBU+recon pairs (all the generic-grid keyframes with 64x64 leaves); legacy-path artifacts, HBD artifacts and the gate stay unchanged.

- `src/l6_pipeline/pipeline.cpp`: new `IntraModeChoice64` (`mode`, `angle`, `qc[1024]`, `dq[1024]`, `eob`, `pred[4096]`) and `chooseIntraLumaMode64(const KeyframeGridCtx& g, int px, int py, bool hasTop, bool hasLeft, int nTopPx, int nLeftPx, uint8 aboveLeft, int aboveMode, int leftMode, int topRightPx, IntraModeChoice64* out)`, placed immediately before `encodeKeyframeGridLeaf64`. The P3-8a/P3-8b helper is templated on B but is TX_8X8/TX_16X16-specific (it runs `chooseIntraLumaTxt<B>` and the filter-intra estimate), so the 64x64 search is explicit. At BLOCK_64X64: the luma transform is the single `TX_64X64` DCT_DCT (DCTONLY -> no tx-type symbol and no TXT search), filter-intra is not allowed (`filter_intra_allowed_bsize` <= 32x32 -> no flag and no filter-intra cost), bottom-left reference pixels are never available at sb 64, and above-right reference pixels are available only when the leaf is not on the tile's top row and has pixels to its right inside the tile.
- Per candidate (`chooseIntraLumaMode64`): the 13 luma modes DC_PRED..PAETH_PRED with the 7 angle deltas -3..+3 for the directional modes V_PRED..D67_PRED. `vw = min(64, g.W - px)` and `vh = min(64, g.H - py)`; the neighbour buffers are `above[128]` (`nTopPx + topRightPx` pixels, topRightPx can reach 64) and `left[64]`, gathered from `g.reconY` plus `aboveLeft` (`(px - 1, py - 1)` when both edges exist). `intra::buildIntraPredictors(pred, 64, mode, delta, 64, 64, aboveLeft, above, nTopPx, topRightPx, left, nLeftPx, 0, nctx, 0)` builds the 64x64 8-bit predictor (filter-intra mode 0 / disabled at 64x64); the residual is formed over the visible `vw x vh` region only (`residual[y * 64 + x]` for x < vw, y < vh, zero elsewhere), transformed by `fwdTxfm2d64x64(residual, cb, 64, DCT_DCT)`, the top-left 32x32 of the 64x64 coefficients is compacted in raster order into `cbTok[1024]` (`cbTok[r * 32 + c] = cb[r * 64 + c]`), quantized by `quantizeFp64x64Token(cbTok, g.qt, g.lscan32, qc, dq, &eob)` (raster qc, eob as scan index), and the reconstruction SSE is computed by expanding `dq` back into a 64x64 block (`dq64[r * 64 + c] = dq[r * 32 + c]`), copying `pred`, running `invTxfm2dAdd64x64(dq64, blk, 64, DCT_DCT)` and comparing `blk[y * 64 + x]` against `g.srcY->at(px + x, py + y)` over the visible `vw x vh` region; when eob == 0 the SSE is predictor-vs-source over `vw x vh`. `g.srcY->at()` is never read outside the frame.
- Rate: `l16_rdo::txbEstimateCoeffBits` with a `TxbEstimateCtx` copied from the 8-bit `chooseIntraLumaTxt` pattern (me, mdsSubresStep = 0, mdsFastCoeffEstLevel = 1, levelsBuf, coeffContexts, lumaMode = mode, filterIntraMode = 5, isInter = false, reducedTxSet = true, zero skip/DC contexts, allowUpdateCdf = 0, fc = fcSyntax = nullptr), `bufs.yBuffer = (const uint8*)qc`, `tin.txSize = entropy::TX_64X64`, `tin.txType = 0`, component luma. The total rate is `me.yModeFacBits[topCtx][leftCtx][mode] + tout.y` plus `me.angleDeltaFacBits[mode - kDirFirst][delta + kMaxDelta]` for the directional modes (no filter-intra cost, no TXT/tx-type symbol); cost = `RDCOST(g.txtLambda, rate, sse << 4)` with the keyframe full lambda; ties keep the first candidate (strict `<`).
- `encodeKeyframeGridLeaf64` is restructured: the lossless branch is kept verbatim (DC_PRED over the 16x16 mi, UV mode row with cflAllowed = 0, lossless luma and chroma, return). The lossy branch computes `topRightPx = (hasTop && px + 64 < g.tileX1) ? min(64, g.tileX1 - (px + 64)) : 0` (bottom-left 0), runs `chooseIntraLumaMode64` when `g.qindex > 0 && g.txtTables` (otherwise the previous fixed DC predictor + TX_64X64 DCT_DCT fallback fills the same choice struct, reusing the outer `pred` buffer after memset), records `choice.mode` over the 16x16 mi in `modeAbove`/`modeLeft`, copies `qc` to `g.coeffsY[idx * 1024 + i]` and sets `eobsY[idx] = choice.eob`, and emits `writeKfLumaMode(BLOCK_64X64, mode, topCtx, leftCtx, angle)`, `writeUvMode(..., cflAllowed = 0, luma_mode, UV_DC_PRED)`, luma `writeBlockCoeffs(..., choice.qc, g.lscan32, TX_64X64, BLOCK_64X64, choice.eob, miRow, miCol, 1, choice.mode, COMPONENT_LUMA, DCT_DCT, g.qindex, 0, g.lumaMiCols, g.lumaMiRows)`; the reconstruction expands `choice.dq`, copies `choice.pred`, applies `invTxfm2dAdd64x64(dq64, blk, 64, DCT_DCT)` and writes the visible `vw x vh` pixels to `g.reconY`. The chroma block after luma is unchanged (UV_DC_PRED for 64x64 leaves).
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`: the `readBack` oracle no longer asserts `mode == DC_PRED` and `angle == 0` for `b == 64` (64x64 leaves now decode the recorded mode/angle and every per-mi context follows it). New `modeTile128(bool vertical)` fixture (128x128 8-bit monochrome): leaf 0 (0,0) = 180 throughout; V: leaf 1 (64,0) (above the target) = 180 and leaf 2 (0,64) (left of the target) = 60; H swaps them; target leaf 3 (64,64) = 180; aboveLeft (63,63) stays 180 from leaf 0, so DC/PAETH are pulled to the wrong edge while V_PRED/H_PRED copies the true edge. Two new tests:
  * `P3-8f: 8-bit keyframe 64x64 leaf luma mode search selects V_PRED for a vertical copy`: modes[0] == DC_PRED, modes[3] == V_PRED, angles[3] == 3.
  * `P3-8f: 8-bit keyframe 64x64 leaf luma mode search selects H_PRED for a horizontal copy`: modes[0] == DC_PRED, modes[3] == H_PRED, angles[3] == 3.
  * Existing `P3-8b: 8-bit keyframe 16x16 leaf luma mode search selects H_PRED for a horizontal copy` updated: its top-left 64x64 leaf 0 carries the stripe at row 63 cols 16..31, so the P3-8f search picks V_PRED with raw angle 3 for it; the old `modes[0] == DC_PRED` check became `modes[0] == V_PRED` + `angles[0] == 3`. The P3-8a tests and the P3-8b V test keep their existing leaf-0 DC_PRED expectation.

TDD / RED / GREEN
- RED (`red_p3_8f_l6.log`, new test file against the P3-8e `pipeline.cpp`): 2 cases, 60 assertions, 56 passed / 4 failed - modes[3] 0 vs V_PRED (1) and angles[3] 0 vs 3, modes[3] 0 vs H_PRED (2) and angles[3] 0 vs 3; the forced-tree read-back of the 128x128 tile is otherwise fully in sync.
- GREEN (`green_p3_8f_l6.log`): `*P3-8f*,*P4-3*` 12 cases, 269,585 assertions passed; `*P3-8*` 26 cases, 2,950 assertions passed (`green_p3_8f_p38_tests.log`).
- Partial-leaf determinism bug: the first implementation scored the full 64x64 (residual and SSE loops over 64x64), so partial leaves read `g.srcY->at()` out of frame. On 176x168 (partial 48x64, 64x40, 48x40 leaves) the same byte-identical CLI input produced different OBU sizes across runs: 9986/9880/9661 B, then (after one rebuild) 9582/9590/9877/9591 B, while the P3-8e CLI was deterministic at 9594 B sha `A18F4FC3D6C7686A9AD89968B331CC833587186B991921A448AE1D9B83C17B47`. Fix: residual and both SSE loops run over `vw x vh` only; after rebuild (pipeline SHA `6855AB4C5045D9213A1BCDE16B5C2C6A28AF686FF2EEDE5A428A681ECD46FB49`) 3 CLI runs per fixture gave identical sizes and hashes and matched the re-baselined goldens (`determinism_p3_8f.log`): 176x168 9488 B sha `FF3CFBFDAD3258D1508A5D67215AB396B042F6A6BAFD2C91DA6B1F3597041658`, 176x144 7010 B sha `D851A7C6BAD56187D61F68B23413C0F63A47F03F433D487D961C3FA1715B6826`; the probe re-checks two runs each for 176x168 and 176x144.
- Artifact re-baseline (`regen_p3_8f_artifacts.py`, `regen_p3_8f_artifacts.log`; old = P3-8e CLI `av1_gpu_cli_p3_8e.exe`, new = P3-8f CLI `av1_gpu_cli_p3_8f.exe`; fixtures in `build/n2_ref_probe/p3_8f_artifacts/`): all 10 fixtures reproduce the committed pre-change OBU and recon raw exactly with the P3-8e CLI (`old_cli_matches_committed_obu=True old_cli_matches_committed_raw=True` for grid_128x64, grid_128x128, grid_192x128, grid_176x168, grid_128x64_mono, keyframe_176x144, keyframe_1280x720, tiles2_128x128, tiles4_256x128, f0_4frame). New values (OBU, old -> new B, new sha; recon raw old -> new sha):
  * `structural_keyframe_grid_128x64.obu` 2,153 -> 2,085 B, sha `8D79C8BE8A4FAB74E63B27E8C5D780D07994E0356E3C100A3F71D3867B89C69D` -> `1C67FFB14E7ED64F258CEE7F66FFB492687437CC1AC051DC51803D425A00783A`; `keyframe_grid_128x64_recon.raw` 12,288 B, sha `3BC641068CBE4ECDBB88DA798AA5FC375D79C31A9B9D4D584BCA711F20F43D70` -> `A107F9698B0EE23938DBAD3C9219F7FAEF7E4EFE87A22A01F74CD07BA9292888`.
  * `structural_keyframe_grid_128x128.obu` 4,269 -> 4,206 B, sha `1B81F225D0A258EB45F843E99D03DF3DDBFF29237DBF8439B92922E59D5AD3A4` -> `B94D1C6046DF20B0C0DA1EF705B2974C700612F15A0FB9DBA8CCD489D3789250`; `keyframe_grid_128x128_recon.raw` 24,576 B, sha `C2837AB816F2272D3635051918D5B479685E63F09CF261B94D96F89FD48F2F91` -> `D993767678EE069089702480249086E6B787308E4C75443125D2243452220ECB`.
  * `structural_keyframe_grid_192x128.obu` 6,443 -> 6,289 B, sha `74D2458304A314148500FFBCCBE4EC40737DF98F24CD9A65A74A34430AC23A3A` -> `A647A0E107458AC4969A5859A7F2128756CA071ED62535D297BCB927631B34B8`; `keyframe_grid_192x128_recon.raw` 36,864 B, sha `A6D187BBBE0AE3EB45DC388EA1F88756EB6712607F18EF403FBFE9F2B16ED4FB` -> `65DB674326F31E9A9AA8DCB024B91EAE92B9AAE55CA8F47B6A68C78E22AF5A37`.
  * `structural_keyframe_grid_176x168.obu` 9,594 -> 9,488 B, sha `A18F4FC3D6C7686A9AD89968B331CC833587186B991921A448AE1D9B83C17B47` -> `FF3CFBFDAD3258D1508A5D67215AB396B042F6A6BAFD2C91DA6B1F3597041658`; `keyframe_grid_176x168_recon.raw` 44,352 B, sha `40101DC5A85A3E09D71005CE2800A9F413F549A7237B4D54D4E2B0F9BF7B63D3` -> `FA0E438ED29F4876718043F70EDD8348C2FD040693AC51BEB9889666E2F8B1B5`.
  * `structural_keyframe_grid_128x64_mono.obu` 785 -> 716 B, sha `351578D4E621AB9E02A19FE27D0944422E482D2481FD92450018968E9FE63AA8` -> `251C0367DECFD20EEAA87FB1492670E63E460E58F4E8E472060897ABE1F39654`; `keyframe_grid_128x64_mono_recon.raw` 8,192 B, sha `6EFD3CB83A99886C65419640925AE0AA4B0ABF1FBC1A367364C0441CF3E2C433` -> `9EDEBEF5A766CD5B7043CC51CDB915E7D0BFB108A4C6E9F7D070F26B8889D318`.
  * `structural_keyframe_176x144.obu` 7,120 -> 7,010 B, sha `E2517E99B2839AFD24B0A6151F2D0D7C55A24C223F48A1E9AA29027DB8545024` -> `D851A7C6BAD56187D61F68B23413C0F63A47F03F433D487D961C3FA1715B6826`; `keyframe_176x144_recon.raw` 38,016 B, sha `5B5E33E60D5E8C90952964F267C733E2F52DA80D6ED229B846F162174E14D1BD` -> `EDA79FF2EC36E8B63B87AB5639D244CE6E63AC2D9D0E532907DA4D4BD29F4FC5`.
  * `structural_keyframe_1280x720.obu` 239,449 -> 230,706 B, sha `C77A983D83CBA408F9A39DFF7848C3DA633B63380736E12BB22957557278A240` -> `E11341B5E17CE59C5A58BE8BB131900D07200D94DE5C7D12A1B82BF73CAA693F`; `keyframe_1280x720_recon.raw` 1,382,400 B, sha `7420970230B542EF2E4EF6D23F9C59FFB245E4090F6E0A483C5FF9210BC026EC` -> `F3A81FA1558B5B8DAEF2F6FFA1A732D065FB9632D0DADF97F48401C251304CCB`.
  * `structural_keyframe_128x128_tiles2.obu` 4,278 -> 4,289 B, sha `50B51A9F06B71D052D4E66E2392FEAA9E9A7DA7C2DB3EC8AFF3F847D84B3A2CE` -> `1D554863CDD01B4980250DE936083D9268311B931D4AE168004E23EC1848CF11`; `keyframe_128x128_tiles2_recon.raw` 24,576 B, sha `292A46EFCB6EDCAFD32E10064C5A6B5A3BC52DD42D2FE45302DEFFDC3B8B8C8F` -> `EC8BC7055D4C8E0567A91FB4505219D93A9DAA6315A7717A7FC0833EF245C4AE`.
  * `structural_keyframe_256x128_tiles4.obu` 8,643 -> 8,512 B, sha `FDE30FBBF20F10E40482C4093DB2DB764699F9A55F3343EE289D6C4546C7A7EF` -> `E5BAED8B0753CED33FC0DC653650F476B0D8BFC3F62E82EDBE2D69D7E93B1D1A`; `keyframe_256x128_tiles4_recon.raw` 49,152 B, sha `85B9A83AC869D5EA744ADCE6AB577D117169D77C124D788BB76D40BD89F17058` -> `B1B32A599FE18B58BE9DA0A96383C05539A22921C994067327E16C2B0D4096C5`.
  * `structural_f0_4frame.obu` 658 B sha `AD6A430A6AC5497D3D126BDF7D2D17008EF7407E603C796B61718CFE25668915` and `f0_4frame_recon.raw` 24,576 B sha `E80E464293A7F5D149DEDC9A996CD7FE86EAB0B66A9476A41CF20E8C32EA3A39` unchanged (the 64x64 all-intra F0 stream uses the legacy path).
- Mutation, 8-bit 64x64 candidate loop restricted to DC_PRED (`mode <= DC_PRED` in `chooseIntraLumaMode64`, `mut_p3_8f_dc64_l6.log`): full l6 602 cases, 599 passed / 3 failed, 1,499,442 assertions, 1,499,436 passed / 6 failed - the two P3-8f tests and the P3-8b H leaf-0 expectation; P3-8a and the P3-8b V test stay green. After restoring from the saved copy, touching pipeline.cpp's mtime, rebuilding and verifying pipeline SHA `6855AB4C5045D9213A1BCDE16B5C2C6A28AF686FF2EEDE5A428A681ECD46FB49`, the full l6 suite was re-run: 602/602, 1,499,118 (`l6_final2_p3_8f.log`); CLI tests re-run: 79/79, 947,129 (`cli_final2_p3_8f.log`).
- Full suites: l6 602/602 cases, 1,499,118 assertions (`l6_final2_p3_8f.log`); l8 68/68, 11,585 (`l8_final_p3_8f.log`); l19 84/84, 187,244 (`l19_final_p3_8f.log`); l17 205/205, 167,885 (`l17_final_p3_8f.log`); l15 312/312, 31,611 (`l15_final_p3_8f.log`); `av1_cli_tests` 79/79 cases, 947,129 assertions (`cli_final2_p3_8f.log`; was 955,958 at P3-8e - the per-byte equality loops over the re-baselined streams shrink with them, e.g. 1280x720 -8,743 B, 176x168 -106 B, 176x144 -110 B, 192x128 -154 B, 128x128 -63 B, 128x64 -68 B, mono -69 B, tiles4 -131 B, tiles2 +11 B; the C ABI residue-class keyframe case and the P4-3 CLI artifact case now pass).
- Decoder validation (`probe_p3_8f.py`, `probe_p3_8f_run.log`; old = P3-8e CLI `av1_gpu_cli_p3_8e.exe`, new = P3-8f CLI `av1_gpu_cli_p3_8f.exe`; 20 cases plus 2 determinism re-checks; every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`): PROBE_OK. 8-bit textured 128x128 64x64-leaf V/H patterns: C420 101 -> 107 B (V) / 101 -> 83 B (H), Cmono 99 -> 105 B (V) / 98 -> 80 B (H), C444 99 -> 105 B (V), C422 99 -> 81 B (H); last-frame luma SSE 280,448 -> 279,296 (V) and 275,520 -> 273,536 (H) for all six. 8-bit grids with 64x64 leaves: 128x128 8,559 -> 8,393 B (SSE 3,721,768 -> 3,722,201), 128x64 4,272 -> 4,139 B (SSE 1,836,824 -> 1,836,865), 192x128 12,893 -> 12,595 B (SSE 5,749,190 -> 5,747,651), 176x144 14,271 -> 13,991 B (SSE 5,425,680 -> 5,404,833), 64x176 6,428 -> 6,464 B (SSE 2,622,030 -> 2,588,463), 176x168 19,140 -> 18,926 B (SSE 7,167,474 -> 7,095,947), 128x128 C444 24,659 -> 24,493 B and C422 13,922 -> 13,756 B (same luma SSE as C420, 3,721,768 -> 3,722,201). The 128x128 and 128x64 gradients are RD-optimal, so their luma SSE rises slightly (+433 / +41) while the streams shrink; the other grids lower frame-level luma SSE. Controls byte-identical: 8-bit 32x32 grid (245 B), 8-bit 128x128 lossless (20,209 B), 8-bit 72x72 8x8 V pattern (92 B), 8-bit 64x64 2-frame legacy stream (2,143 B), 10-bit 128x128 grid (2,867 B), 64x64 4-frame `--gop 4` (2,060 B). Determinism re-checks: 176x168 18,926 B and 176x144 13,991 B identical across two runs.
- Conformance matrix re-run: PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8f.log`); `docs/conformance_matrix_2026-12-18.md` is regenerated by the matrix script and updated in the same commit: 14 lines change (A-24 4,289 B, A-25 8,512 B; B-13..B-19 sizes 2,085/4,206/6,289/9,488/716/7,010/230,706 B and the note now reads luma mode search on 64x64 leaves (P3-8f) and 16x16 edge leaves (P3-8b); B-20/B-21 CLI streams 4,289/8,512 B; B-23/B-24 artifacts 4,289/8,512 B; the P4-4 note 4,289/8,512 B and 32 + 12 + 4289 = 4,333 B). Legacy probes (`probes_after_p3_8f_run.log`): 16/16 ALL_OK. Low-delay P GM/IFS probes: `probe_ldp_gm_hbd.py` 42 ALL_OK, `probe_ldp_gm_444.py` 30 ALL_OK, `probe_ldp_gm.py` 22 ALL_OK, `probe_ldp_gm_rest.py` 5 ALL_OK.
- Proof-matrix part 3: 9 blocks, 936 cases, 0 failed, 609.4 s (`size3_run_p3_8f.log`); part 4: 7 blocks, 1,392 cases, 0 failed, 907.9 s (`size4_run_p3_8f.log`); cumulative 16,200 cases, 0 failures. Note: the low-delay P frame-0 keyframe and the legacy 64x64 path are unchanged, so these matrices re-run the same counts.
- Full Release CTest 25/25 in 322.37 s (`ctest_release_gm17.log`); full Debug ASan CTest 25/25 in 2001.03 s (`ctest_asan_p3_8f.log`); byte-safe GATE unchanged (920,796 B / 442 lines, SHA-256 `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8f.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8f.log`). Citation audit on a clean worktree at the P3-8e base commit with the seven updated docs copied in: `tools\cite_check.ps1` exit 0 (`cite_check_p3_8f_clean.log`).
- Evidence files: `build/n2_ref_probe/red_p3_8f_build.log`, `red_p3_8f_l6.log`, `green_p3_8f_build.log`, `green_p3_8f_l6.log`, `green_p3_8f_p38_tests.log`, `patch_8bit64_p38f.py`, `pipeline_p38f_before.cpp`, `pipeline_p38f_current.cpp`, `mut_p3_8f_build.log`, `mut_p3_8f_dc64_l6.log`, `regen_p3_8f_artifacts.py`, `regen_p3_8f_artifacts.log`, `p3_8f_artifacts/`, `determinism_p3_8f.log`, `l6_before_rebase_p3_8f.log`, `l6_after_rebase_p3_8f.log`, `l6_final2_p3_8f.log`, `l8_final_p3_8f.log`, `l19_final_p3_8f.log`, `l17_final_p3_8f.log`, `l15_final_p3_8f.log`, `cli_final2_p3_8f.log`, `probe_p3_8f.py`, `probe_p3_8f_explore.log`, `probe_p3_8f_run.log`, `probes_after_p3_8f_run.log`, `probe_ldp_gm_hbd_after_p3_8f.log`, `probe_ldp_gm_444_after_p3_8f.log`, `probe_ldp_gm_after_p3_8f.log`, `probe_ldp_gm_rest_after_p3_8f.log`, `size3_run_p3_8f.log`, `size4_run_p3_8f.log`, `ctest_release_gm17.log`, `ctest_asan_p3_8f.log`, `fate_after_p3_8f.log`, `gate_out_p3_8f.txt`, `cite_check_p3_8f_clean.log`, `conformance_matrix_p3_8f.log`.

Limits: keyframe luma mode search is now wired on every keyframe luma leaf size - the 8-bit keyframe 16x16/8x8/64x64 lossy leaves and the HBD (10/12-bit) keyframe 16x16/8x8/64x64 lossy leaves (13 modes + 7 angle deltas for directional modes with the reference above-right/bottom-left edge availability; 8-bit single-tile and multi-tile, HBD single-tile). Keyframe chroma stays UV_DC_PRED (no CFL search), all lossless leaves and the pinned legacy 64x64 path stay DC_PRED, and keyframe 64x64 leaves stay DCT_DCT only (DCTONLY: no TXT/tx-type symbol, no filter-intra). Intra TXT runs on the 8-bit and HBD keyframe 16x16/8x8 lossy luma leaves and on the four low-delay P leaves. Non-reduced tx sets, filter-intra/CFL search, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain parked/documented no-ops in the pinned build. The other named gaps are unchanged (full reference-shaped HBD full-RD decision for 4:2:0/mono, partition search, OBMC/warped-local/inter-intra injection, CRF/TPL, two-pass, VBR; AFFINE not produced; CuPort out of scope; Candidate B/B3 held; film grain parked).

## Filter-intra mode search on the 8-bit keyframe 8x8/16x16 lossy leaves (P3-8g) (2027-01-01)

The P3-8a/P3-8b/P3-8f keyframe luma searches covered the 13 regular modes and their angle deltas on the 8-bit 8x8, 16x16 and 64x64 lossy leaves but never tried filter-intra, even though the pinned allintra ENC_MR sequence enables it. This slice appends the five FI candidates on the 8x8/16x16 leaves (FI is not allowed above 32x32), fixes a wrong port mapping in the tx-type rate table, and pins both with tests. No committed artifact changed.

- `src/l6_pipeline/pipeline.cpp`: `IntraModeChoice<B>` gained `filterIntra` (0..4, 5 = FILTER_INTRA_MODES). `chooseIntraLumaTxt<B>` gained `filterIntraMode`; the tx-type rate row and `TxbEstimateCtx.filterIntraMode` use `fimodeToIntradir[filterIntraMode]` while the luma mode symbol stays DC_PRED. `initKeyframeTxt` derives `filterIntraOnCost8/16` (flag=1) and `filterIntraModeCost[5]` from the frame-start default CDFs next to the existing flag=0 costs. `chooseIntraLumaMode<B>` appends the FI loop after the regular modes: luma mode DC_PRED, angle 0, `intra::buildIntraPredictors(..., filterIntraMode=fi)` from the same edges, the same TXT search with `filterIntraMode=fi`, and rate = `yModeFacBits[topCtx][leftCtx][DC_PRED]` + coefficient/tx-type bits + `filterIntraOnCost` + `filterIntraModeCost[fi]`; `RDCOST(g.txtLambda, rate, sse << 4)`, strict `<`, regular candidates first then FI 0..4 (reference order, mode_decision.c:3298-3345 and :3650-3655). Emission in `encodeKeyframeGridLeaf16`/`encodeKeyframeGridLeaf8`: `writeFilterIntra(bsize, choice.filterIntra)` replaces the hardcoded flag-0 symbol; `writeBlockCoeffs` receives the mapped intra direction for FI candidates; modeAbove/modeLeft and the UV mode CDF row follow the DC_PRED luma mode; chroma remains UV_DC_PRED.
- `src/l16_rdo/rate_est.cpp`: `fimodeToIntradir` corrected to the reference table (common_utils.c:33) {DC_PRED, V_PRED, H_PRED, D157_PRED, DC_PRED}; the port had PAETH_PRED (12) at index 4. libaom (`av1/common/blockd.h`) has the same DC_PRED mapping. This is the tx-type CDF row for FILTER_PAETH_PRED, so a wrong table would desynchronise real decoders whenever that mode carries a coded residual.
- Tests: `test_p4_3_keyframe_grid.cpp` adds `P3-8g: 8-bit keyframe 8x8 leaf luma search selects every filter-intra mode` (72x72 mono, leaf 17 at (64,64), five modes, target SSE 0), `P3-8g: 16x16 leaf ...` (128x96 4:2:0, leaf 3 at (16,64), five modes, target SSE 0), and `P3-8g: coded filter-intra residual uses the mapped tx-type context` (FILTER_PAETH with a +96 corner delta, eob > 0). The fixtures rebuild the target leaf source as an exact FI prediction of the first pass's reconstructed above/left edges; the target leaf is coded after those neighbours, so its source change cannot move them. `readBack` now reads `readFilterIntra`, records the FI mode per leaf, and passes the mapped intra direction to the luma `readBlockCoeffs` chain. `test_rate_est.cpp` adds `l16_rdo fimodeToIntradir matches the reference mapping` and corrects the oracle table in the enumerated tx-type test to {0, 1, 2, 6, 0}.
- RED (`red_p3_8g_l6.log`, `red_p3_8g_l16.log`): l6 3 cases, 1,654 assertions, 1,615 passed / 39 failed (modes[target] not DC_PRED, fi[target] 5 vs f, eobsY[target] != 0); l16 2 cases, 21,893 assertions, 21,398 passed / 495 failed (fimodeToIntradir[4] 12 vs 0 plus the enumerated transformTypeRateEstimation rows).
- GREEN (`green_p3_8g_l6_focus.log`, `green_p3_8g_l16_focus.log`): focused l6 3 cases / 1,726 assertions; focused l16 2 cases / 21,893 assertions. Full suites: l6 605/605, 1,500,955 (`l6_after_p3_8g.log`); l16 458/458, 7,402,982 (`l16_after_p3_8g.log`); l8 68/68, 11,585 (`l8_after_p3_8g.log`); l19 84/84, 187,244; l17 205/205, 167,885; l15 312/312, 31,611; CLI 79/79, 947,129 (`cli_after_p3_8g.log`).
- Committed artifacts: none changed. The CLI golden test compares the P3-8g CLI output byte-for-byte with all seven generic-grid OBU+recon pairs (including 176x144 and 1280x720 with 16x16 leaves) and passes; the P3-8f CLI reproduced the committed bytes before the change. No artifact re-baseline was needed. The regenerated matrix doc refreshes 9 rows (B-20/B-21/B-22, B-33..B-36, B-39/B-40) whose committed sizes lagged the P3-8f/P3-8g fixture outputs; the matrix verdict stays PASS 72 / FAIL 0 / SKIP 0.
- Decoder validation (`probe_p3_8g.py`, `probe_p3_8g_run.log`; old = P3-8f CLI `av1_gpu_cli_p3_8f.exe`, new = P3-8g CLI `av1_gpu_cli_p3_8g.exe`; 24 cases plus 2 determinism re-checks): all five FI modes selected on 8x8 (72x72 mono; C420 f3/f4) and 16x16 (128x96 C420; C444/C422/Cmono spot checks), target luma SSE -> 0; OBU 8x8 Cmono 527/526/526/527/528 -> 525 B, C420 1,305 -> 1,303 B / 1,307 -> 1,304 B; 16x16 C420 3,056/3,046/3,031/3,059/3,046 -> 3,005 B, C444 8,783 -> 8,743 B, C422 4,754 -> 4,701 B, Cmono 1,295 -> 1,255 B; FFmpeg/libdav1d == libaom-av1 == `--recon` on every case. Controls byte-identical: 8-bit 128x128/128x64/176x144/128x96 grids, 128x128 lossless, 10-bit 128x128/176x144 grids, 64x64 4-frame `--gop 4`. The generic 72x72 mono grid (8x8 leaves) changes 1,087 -> 1,086 B as the new candidate is selected.
- Gates: Release CTest 25/25 in 323.24 s; Debug ASan CTest 25/25 in 1994.75 s; GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 936 cases / part 4 1,392 cases, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK; citation audit on a clean worktree at the P3-8f base with the seven updated docs copied in (`tools\cite_check.ps1`, `cite_check_p3_8g_clean.log`) exit 0 (doc-set counts recorded in the commit message).

Limits: FI search runs on the 8-bit keyframe 8x8/16x16 lossy luma leaves. Chroma stays UV_DC_PRED and its UV rate is not part of the luma choice, so the reference FI-derived UV mode is not emitted or searched. HBD (10/12-bit) keyframe 8x8/16x16 FI search, keyframe chroma mode/CFL search, non-reduced tx sets, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain open/parked. All 64x64 keyframe leaves, lossless leaves and the legacy 64x64 path are unchanged.

## Filter-intra mode search on the HBD (10/12-bit) keyframe 8x8/16x16 lossy leaves (P3-8h) (2027-01-01)

P3-8g added the five filter-intra candidates to the 8-bit keyframe 8x8/16x16 luma search. This slice mirrors it on the high-bit-depth chain (10-bit and 12-bit), so every keyframe luma leaf size at both 8-bit and HBD now searches the regular and filter-intra candidates; committed artifacts stay byte-identical.

- `src/l6_pipeline/pipeline.cpp`: `chooseIntraLumaTxtHb<B>` gained `filterIntraMode`; the tx-type rate row and `TxbEstimateCtx.filterIntraMode` use `fimodeToIntradir[filterIntraMode]` while the luma mode symbol stays DC_PRED. `IntraModeChoiceHb<B>` gained `filterIntra`. `chooseIntraLumaModeHb<B>` appends the FI loop after the regular modes: luma mode DC_PRED, angle 0, `intra::buildIntraPredictorsHigh(pred, B, DC_PRED, 0, B, B, aboveLeft, above, hasTop ? B : 0, topRightPx, left, hasLeft ? B : 0, bottomLeftPx, nctx, fi, false, bd)`, the same HBD TXT search with `filterIntraMode=fi`, and rate = `yModeFacBits[topCtx][leftCtx][DC_PRED]` + coefficient/tx-type bits + `filterIntraOnCost` + `filterIntraModeCost[fi]`; `RDCOST(txtLambda, rate, sse << 4)`, strict `<`, regular then FI 0..4. `encodeFrameKeyframeGridHbd10Q` derives flag=1 costs from `fic8[1]`/`fic16[1]` and mode costs from `fc->filter_intra_mode_cdf`. Lossy HBD leaf16/leaf8 emission uses `writeFilterIntra(bsize, choice.filterIntra)` instead of the hardcoded flag-0 symbol and passes the mapped intra direction to `writeBlockCoeffs`; modeAbove/modeLeft and the UV mode CDF row follow DC_PRED; chroma stays UV_DC_PRED. HBD lossless branches, the HBD 64x64 leaf and all 8-bit paths are unchanged.
- Tests: `test_p4_10_hbd.cpp` gains `runTxt(..., int bd = 10)`; `ModeTileRead` records `fis` and `eobs`; `readHbdModeTileMono` and `readTxtTile16x16` read `readFilterIntra` and use the mapped intra direction for the luma `readBlockCoeffs` chain. New `FiInput10`/`fiInput10` builds exact-FI-prediction targets from the first pass's reconstructed edges (10/12-bit), and four tests were added: `P3-8h: HBD 10-bit keyframe 8x8 leaf luma search selects every filter-intra mode` (72x72 mono leaf 17), `... 16x16 leaf ...` (80x80 mono leaf 9), `P3-8h: HBD 12-bit keyframe 8x8 filter-intra prediction is selected` (f=4, 72x72 mono), and `P3-8h: HBD coded filter-intra residual uses the mapped tx-type context` (FILTER_PAETH +384 corner delta, eob>0).
- RED (`red_p3_8h_l6.log`): 4 cases, 699 assertions, 649 passed / 50 failed (modes not DC_PRED, fi[target] 5 vs f, eobs[target] != 0, target recon diff). GREEN focus (`green_p3_8h_l6_focus.log`): 4 cases / 735 assertions. Full l6 609/609, 1,501,801 (`l6_after_p3_8h.log`); l16 458/458, 7,402,982 (`l16_after_p3_8h.log`); l8 68/68, 11,585 (`l8_after_p3_8h.log`); l19 84/84, 187,244; l17 205/205, 167,885; l15 312/312, 31,611; CLI 79/79, 947,129 (`cli_after_p3_8h.log`).
- Committed artifacts: none changed. The CLI golden test compares the P3-8h CLI output byte-for-byte with all seven generic-grid OBU+recon pairs and passes; the committed HBD 128x128 artifact has only 64x64 leaves and its recon check passes. No re-baseline; matrix doc unchanged (PASS 72 / FAIL 0 / SKIP 0).
- Decoder validation (`probe_p3_8h.py`, `probe_p3_8h_run.log`; old = P3-8g CLI `av1_gpu_cli_p3_8g.exe`, new = P3-8h CLI `av1_gpu_cli_p3_8h.exe`; 27 cases plus 2 determinism re-checks): all five FI modes selected on 10-bit 8x8 (72x72 mono; target SSE old 1,692-4,369 -> 0), 10-bit 16x16 (80x80 C420; old 4,059-8,542 -> 0) and 12-bit 8x8 (72x72 mono; old 31,591-51,116 -> 0); 10-bit 16x16 C444/C422 and 12-bit 16x16 C420/C444 spot checks also target SSE 0. OBU: 10-bit 8x8 542/541/541/541/541 -> 541 B; 10-bit 16x16 C420 1,614/1,615/1,612/1,613/1,618 -> 1,609 B; 12-bit 8x8 592/594/593/592/591 -> 589/590/590/589/590 B; 10-bit 16x16 C444 4,624 -> 4,615 B, C422 2,531 -> 2,528 B; 12-bit 16x16 C420 1,638 -> 1,632 B, C444 4,642 -> 4,640 B. FFmpeg/libdav1d == libaom-av1 == `--recon` on every case. Controls byte-identical: 10-bit 128x128/128x64 grids, 12-bit 128x128 grid, 10-bit 128x128 lossless, 8-bit 128x128 grid, 64x64 `--gop 4`; observed HBD 176x144 and 80x80 linear-ramp grids are also unchanged.
- Gates: Release CTest 25/25 in 315.82 s; Debug ASan CTest 25/25 in 1989.95 s; GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`); FATE PASS 32 / FAIL 0; conformance matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 936 cases / part 4 1,392 cases, 0 failures; 16 legacy probes ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK; citation audit (`tools\cite_check.ps1`, `cite_check_p3_8h_clean.log`) exit 0 (doc-set counts recorded in the commit message). The leftover ASan placeholder in the P3-8g project_status/dod_tally/named_deviation_ledger sentences was fixed forward to 1994.75 s in this slice.

Limits: FI search covers the 8-bit and HBD (10/12-bit) keyframe 8x8/16x16 lossy luma leaves. Chroma stays UV_DC_PRED and its UV rate is not part of the luma choice, so the reference FI-derived UV mode is not emitted or searched. Keyframe chroma mode/CFL search, non-reduced tx sets, the ac_bias/psy and tune_ssim arms and update_skip_ctx_dc_sign_ctx remain open/parked. Keyframe 64x64 leaves, lossless leaves and the legacy 64x64 path are unchanged.

## Independent chroma UV mode search on the 8-bit 4:2:0 keyframe 8x8 lossy leaves (P3-8i) (2027-01-01)

P3-8h completed filter-intra search on the HBD keyframe luma leaves. Keyframe chroma had stayed fixed UV_DC_PRED since the grid walk was introduced; this slice starts the reference independent chroma search on the surface where the grid reaches a chroma block of its own: the 8-bit 4:2:0 keyframe 8x8 lossy leaf (4x4 chroma block, one TX_4X4 TU per plane). No committed artifact changed.

- `src/l6_pipeline/pipeline.cpp`: `KeyframeGridCtx` gained per-chroma-mi `uvModeAbove`/`uvModeLeft` (default UV_DC_PRED, reset in both the single-tile and multi-tile entries) for the chroma neighbour filt-type context. New `keyframeChroma420TopRight`/`keyframeChroma420BottomLeft` port `svt_aom_intra_has_top_right`/`_bottom_left` (intra_prediction.c:705-761, :967-1035) for the 4x4 chroma block of the 8x8 leaf (bsize BLOCK_4X4, TX_4X4, ss_x = ss_y = 1, PARTITION_NONE, luma mi coordinates), using the `has_tr_4x4`/`has_bl_4x4` bitmaps verbatim (intra_prediction.c:502-509, :766-772). New `KeyframeChromaChoice`/`chooseKeyframeChroma4208` implement `search_best_independent_uv_mode` (product_coding_loop.c:7466-7734): 13 UV modes x 7 angle deltas for UV_V_PRED..UV_D67_PRED plus the 5 non-directional modes = 61 candidates; chroma variance fast loop (`analysis::variance4x4` over Cb and Cr) with the reference stable selection sort; full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when it is outside them (17); per candidate the predictor through `intra::buildIntraPredictorsUv` from the reconstructed chroma edges and the chroma neighbour UV modes, tx type `getIntraUvTxType(uvMode, TX_4X4, 1)`, `fwdTxfm2d4x4` -> `quantizeFp4x4` -> `invTxfm2dAdd4x4` on Cb and Cr, reconstruction chroma SSE << 4, `txbEstimateCoeffBits` cb/cr coefficient bits (component chroma, frame-start default rate tables, zero skip/dc-sign contexts), `getIntraUvFastRate` at the emitted luma row (DC_PRED for filter-intra candidates; no CFL) and `RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4)`, strict < in full-loop order. `encodeKeyframeGridLeaf8` computes the choice before emission, writes `writeUvMode(cfl_allowed = 1, choice.mode, UV mode)` and `writeUvAngleDelta(BLOCK_8X8, uvMode, angle)` for directional UV modes, passes the UV-derived tx type to the chroma `writeBlockCoeffs`, reconstructs chroma from the inverse transform and records the chosen UV mode in `uvModeAbove`/`uvModeLeft`. 16x16/64x64 leaves, 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless chroma keep UV_DC_PRED; the legacy 64x64 path is unchanged.
- Tests: `test_p4_3_keyframe_grid.cpp` extends the read-back oracle to record the decoded UV mode and UV angle delta for every 8x8/16x16 leaf (`yUvModes`/`yUvAngles`) and to read the 8x8 leaf's chroma chain as TX_4X4/BLOCK_4X4 with `defaultScan4x4`; the fixed UV_DC_PRED check on 16x16 leaves is replaced by the recorded mode. New `ChromaTarget420`/`chromaTarget420` builds a 72x72 4:2:0 target whose leaf 17 (64,64) chroma block equals the V/H/PAETH predictor of its reconstructed chroma edges; 6 new P3-8i tests: UV_V_PRED vertical copy, UV_H_PRED horizontal copy, UV_PAETH_PRED copy, UV_V_PRED with angle delta -3, a coded chroma residual under a non-DC mode (corner perturbation; the winner moves to UV_PAETH_PRED with coded coefficients), and the 16x16/64x64 UV_DC_PRED control.
- RED (`red_p3_8i_l6.log`): 6 cases, 1,121 assertions, 1,107 passed / 14 failed (each of the five search tests saw UV mode 0 instead of V/H/PAETH/angle; target eobs nonzero). GREEN focus (`green_p3_8i_l6_focus.log`): 6 cases / 1,122 assertions. Full l6 615/615 cases, 1,501,776 assertions (`l6_after_p3_8i.log`; was 609/609, 1,501,801: +6 cases and +1,122 assertions, -1,150 from replacing the fixed UV_DC_PRED check on 8x8/16x16 non-monochrome leaves with the recorded mode/angle); l16 458/458, 7,402,982 (`l16_after_p3_8i.log`); l17 205/205, 167,885 (`l17_after_p3_8i.log`); l15 312/312, 31,611 (`l15_after_p3_8i.log`); l8 68/68, 11,585 (`l8_after_p3_8i.log`); l19 84/84, 187,244 (`l19_after_p3_8i.log`); CLI 79/79, 947,129 (`cli_after_p3_8i.log`); no golden diff.
- Committed artifacts: none changed. The regenerated 176x168 grid fixture reproduces the committed OBU and recon raw byte-for-byte with both P3-8h and P3-8i (its 8x8-leaf chroma search picks UV_DC_PRED); grid_128x128 and keyframe_176x144 (64x64/16x16 leaves only) are unchanged. No re-baseline; the conformance matrix doc is unchanged (PASS 72 / FAIL 0 / SKIP 0, `conformance_matrix_p3_8i.log`).
- Decoder validation (`probe_p3_8i.py`, `probe_p3_8i_run.log`; old = P3-8h CLI `av1_gpu_cli_p3_8h.exe`, new = P3-8i CLI `av1_gpu_cli_p3_8i.exe`; 16 cases plus 2 determinism re-checks): the new CLI is byte-identical to the old on the controls (80x80/128x128/176x144/176x168 4:2:0, 72x72 4:4:4, 4:2:2, monochrome, lossless, 10-bit, 12-bit, 64x64 gop 4) and changes 8-bit 4:2:0 streams with 8x8 leaves: target chroma SSE old 108/40/110 -> 0 for V/H/PAETH at leaf 17 (OBU 1306/1304/1306 -> 1288 B), generic 72x72 grid 2611 -> 2587 B, 80x72 grid 2813 -> 2786 B; FFmpeg libdav1d and libaom-av1 decode every stream equal to `--recon`.
- Gates: Release CTest 25/25 in 323.39 s (`ctest_release_p3_8i.log`); Debug ASan CTest 25/25 in 2010.76 s (`ctest_asan_p3_8i.log`; pre-existing `golden_gen` link errors in `asan_build_p3_8i.log`, ctest rc 0); GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8i.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8i.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0; proof part 3 936 cases / 588.7 s (`size3_run_p3_8i.log`), part 4 1,392 cases / 876.9 s (`size4_run_p3_8i.log`), 0 failures; 16 legacy probes ALL_OK (`probes_after_p3_8i_run.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8i.log`).

Limits: independent chroma UV mode search runs only on the 8-bit 4:2:0 keyframe 8x8 lossy leaves. CFL is not searched (the reference tests UV_CFL_PRED in the full loop and emits it when it wins; when CFL does not win the final UV mode is the independent `best_uv_mode[luma row]`, which this slice emits). Chroma rate and distortion are not part of the luma mode choice (existing limit), and the UV coefficient-bit estimate uses zero skip/dc-sign contexts like the luma search. Keyframe chroma stays UV_DC_PRED on the 16x16 and 64x64 leaves, 8-bit 4:4:4/4:2:2, HBD and lossless leaves; non-reduced tx sets, the ac_bias/psy and update_skip_ctx_dc_sign_ctx arms remain open.

## Independent chroma UV mode search on the 8-bit 4:2:0 keyframe 16x16 lossy leaves (P3-8j) (2027-01-01)

P3-8i started the reference independent chroma search on the 8-bit 4:2:0 keyframe 8x8 lossy leaf (4x4 chroma block, TX_4X4). P3-8j extends the same search to the 16x16 leaf (8x8 chroma block, TX_8X8), where the P3-8b 16x16-leaf fixtures (176x144, 1280x720) exercise non-trivial chroma top-right/bottom-left availability for the first time. Two P3-8i fidelity defects surfaced and are fixed forward: the chroma availability tables and the UV fast-rate row for filter-intra winners.

- `src/l6_pipeline/pipeline.cpp`: `KeyframeChromaChoiceT<DB>` and `chooseKeyframeChroma420<DB>` are templated on the chroma block size. Same 61 candidates (13 UV modes, 7 angle deltas for the directional ones); fast loop `variancePair8x8` (two-buffer VAR(8,8) via `analysis::varianceCore`, C_DEFAULT/variance.c:141-158/:184-190) summed over Cb/Cr with the reference stable selection sort (strict <); full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17). Per candidate: `intra::buildIntraPredictorsUv` at DB x DB from the reconstructed chroma edges, the decided chroma neighbour modes (`uvModeAbove`/`uvModeLeft`) and the reference top-right/bottom-left availability; `getIntraUvTxType(uv, TX_8X8, 1)`; `fwdTxfm2d8x8` -> `quantizeFp8x8` (uscan8) -> `invTxfm2dAdd8x8` on Cb and Cr; reconstruction chroma SSE << 4; `txbEstimateCoeffBits` at TX_8X8 (frame-start default tables, zero skip/dc-sign contexts); `getIntraUvFastRate` at luma bsize BLOCK_16X16, bwidth/bheight 16 and the reference best_uv_mode row (emitted luma mode for a regular candidate, fimode_to_intramode[fi] for a filter-intra candidate; P3-8m passed the FI symbol DC row and P3-8n fixes that forward); `RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4)`, strict < in full-loop order.
- `src/l6_pipeline/pipeline.cpp` fix-forward (availability): the reference `svt_aom_scale_chroma_bsize` (intra_prediction.c:2492-2544) only scales the small blocks (4x4, 4x8, 8x4, 4x16, 16x4); BLOCK_8X8 and BLOCK_16X16 hit the default arm. With ss_x = ss_y = 1 the chroma availability is therefore the luma 8x8/16x16 availability (`has_tr_8x8`/`has_tr_16x16`/`has_bl_8x8`/`has_bl_16x16`, luma mi coordinates), which `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` already implement. The P3-8i `keyframeChroma420TopRight`/`keyframeChroma420BottomLeft` (BLOCK_4X4 chroma bsize, `has_tr_4x4`/`has_bl_4x4`) are removed. P3-8i's 72x72 probe had every 8x8 leaf on the frame edge, so no non-trivial table index was ever exercised; 128x96 with 16x16 leaves caught the mismatch against both decoders (chroma recon differed in 382 bytes before the fix; both decoders equal recon after).
- `src/l6_pipeline/pipeline.cpp` fix-forward (filter-intra row): a filter-intra luma winner emits luma mode DC_PRED, but the reference assigns it `best_uv_mode[fimode_to_intramode[filter_intra_mode]]` and `best_uv_angle[...]` (mode_decision.c:3323-3327; definitions.h:1304 maps FILTER_DC..FILTER_PAETH to DC_PRED, V_PRED, H_PRED, D157_PRED, PAETH_PRED). Both leaves now pass `l16_rdo::fimodeToIntraMode[fi]` as the UV fast-rate row for an FI winner; the old DC row selected UV_SMOOTH_V_PRED instead of UV_V_PRED on the FILTER_V fixture (`firow_old.log` vs `firow_new.log`; 10 of 55 probed FI fixtures differ).
- `src/l6_pipeline/pipeline.cpp` emission: `encodeKeyframeGridLeaf16` runs the search after the luma choice, writes the chosen UV mode through `writeUvMode(cfl_allowed = 1, choice.mode, chosen mode)` and `writeUvAngleDelta(BLOCK_16X16, uvMode, angle)` when directional, writes chroma `writeBlockCoeffs` with `uscan8`, TX_8X8, BLOCK_8X8, `uv2y(uvMode)` and the UV-derived tx type, rebuilds chroma from the inverse transform and updates `uvModeAbove`/`uvModeLeft` over the 2x2 chroma mi. `encodeKeyframeGridLeaf8` uses `chooseKeyframeChroma420<4>` with the mapped FI row. 64x64 leaves, 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless stay UV_DC_PRED; CFL is not searched.
- Tests: `test_p4_3_keyframe_grid.cpp` generalizes `chromaTarget420` to 8x8 (4x4 chroma) and 16x16 (8x8 chroma) target leaves: it derives the target leaf size from the forced tree, uses the reference luma-based chroma availability and the actual neighbour UV modes decoded from the base walk as the filt-type context, and accepts an optional chroma base. New cases: P3-8j 16x16 UV_V_PRED (custom chroma base whose above row alternates 20/200, left column 200, above-left 100 so the pure vertical copy is the unique zero-residual predictor), UV_H_PRED, UV_PAETH_PRED, UV_V_PRED angle delta -3, coded TX_8X8 chroma residual under a non-DC mode (+48 corner), and a 64x64 UV_DC_PRED control (supersedes the P3-8i 16x16/64x64 control); plus the FI row mapping test (72x72 leaf 17, exact FILTER_V luma predictor, UV_V_PRED target with +24 corner, mapped V_PRED row). RED (`red_p3_8j_l6.log`): 11 cases, 3,654 assertions, 5 failed cases / 14 failed assertions (16x16 leaves emitted UV mode 0 with nonzero target eobs). FI row RED (`red_p3_8j_firow.log`): 1 failed assertion (UV_SMOOTH_V_PRED 11 vs UV_V_PRED 1). GREEN focus (`green_p3_8j_l6_focus.log`): 12 cases / 4,028 assertions. Full l6 621/621 cases, 1,504,682 assertions (`l6_after_p3_8j.log`; was 615/615, 1,501,776: +6 cases, +2,906 assertions).
- Named artifact re-baseline: the committed 16x16-leaf artifacts are regenerated from the committed CLI grid fixture (Y = (3c + 5r + 11) & 0xff, U = (7c + 3r + 29) & 0xff, V = 255 - U, C420, --qp 100); the P3-8i CLI reproduces the prior committed bytes exactly (`regen_p3_8j_artifacts.log`). structural_keyframe_176x144.obu: 7,010 -> 6,936 B, sha 90E8FAFBDA4E22DAA7BEFF2E89C710DB2FA81F231FBFEF122060B924CA3DCD94; keyframe_176x144_recon.raw 38,016 B, sha 79898ACF29F68637A9F3A657C191BC2983E67E7554E1CDF781D8CCB268C27E6B. structural_keyframe_1280x720.obu: 230,706 -> 230,366 B, sha 2C988DC1EABDB3D0D5829742EA5F6FC4F85DB61FF58C64B5CFD3B1107A8C783B; keyframe_1280x720_recon.raw 1,382,400 B, sha 79B939E7C745C9F9206AF7A1F64BCC554161A79CFEB7E07B3D60EE8B8E9101EF. Both: libdav1d == libaom == committed recon raw. Other committed artifacts unchanged (176x168 4:2:0, 128x128, 8-bit 4:4:4/4:2:2, monochrome, lossless, HBD, 64x64 gop 4). Conformance matrix re-run: PASS 72 / FAIL 0 / SKIP 0; `docs/conformance_matrix_2026-12-18.md` refreshed (the two artifact rows and header digest).
- Decoder validation (`probe_p3_8j.py`, `probe_p3_8j_run.log`; old = P3-8i CLI `av1_gpu_cli_p3_8i.exe`, new = P3-8j CLI `av1_gpu_cli_p3_8j.exe`; 25 cases plus 2 determinism re-checks, `cases=25 failed=0 ALL_OK=True`, `PROBE_OK=True`): every case requires enc rc 0 and FFmpeg/libdav1d raw == libaom-av1 raw == `--recon`. 16x16-leaf 4:2:0 streams change: chrH16 target chroma SSE 336 -> 0 (OBU 3,059 -> 2,975 B), chrPAETH16 740 -> 0 (OBU 3,059 -> 2,975 B), grid128x96 6,112 -> 5,958 B, grid80x72 2,786 -> 2,773 B, grid80x64 2,561 -> 2,547 B, grid80x80 3,188 -> 3,120 B, grid176x144 13,991 -> 13,841 B, grid1280x720 462,422 -> 461,750 B. Byte-identical controls: 72x72 4:2:0 grid and its V/H/PAETH chroma targets (P3-8i behavior), 128x128, 176x168, 72x72 and 128x96 4:4:4/4:2:2, 72x72 and 128x96 monochrome, 72x72 and 128x96 lossless, 72x72 10-bit and 12-bit 4:2:0, 64x64 gop 4.
- Gates: Release CTest 25/25 in 329.03 s (`ctest_release_p3_8j.log`); Debug ASan CTest 25/25 in 2006.48 s (`ctest_asan_p3_8j.log`; pre-existing `golden_gen` link errors in `asan_build_p3_8j.log`, ctest rc 0); GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8j.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8j.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8j.log`); proof part 3 936 cases / 589.8 s, part 4 1,392 cases / 875.1 s, 0 failures (`size3_run_p3_8j.log`, `size4_run_p3_8j.log`); l16 458/458 (7,402,982), l17 205/205 (167,885), l15 312/312 (31,611), l8 68/68 (11,585), l19 84/84 (187,244), `av1_cli_tests` 79/79 (946,641); 16 legacy probes 16/16 ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

Limits: independent chroma UV mode search runs on the 8-bit 4:2:0 keyframe 8x8 and 16x16 lossy leaves. CFL is not searched (the reference tests UV_CFL_PRED in the full loop and emits it when it wins; when CFL does not win the final UV mode is the independent best_uv_mode[luma row], which these slices emit). The 64x64 leaves, 8-bit 4:4:4/4:2:2, HBD (10/12-bit) and lossless leaves keep UV_DC_PRED. Chroma rate and distortion are not part of the luma mode choice, and the UV coefficient-bit estimate uses the frame-start default tables with zero skip/dc-sign contexts.

## Independent chroma UV mode search on the 8-bit 4:2:0 keyframe 64x64 lossy leaves (P3-8k) (2027-01-01)

P3-8i and P3-8j covered the 8-bit 4:2:0 keyframe 8x8 and 16x16 lossy leaves; P3-8k extends the same reference independent chroma search to the 64x64 leaf (32x32 chroma block, TX_32X32). The reference call site admits every sq_size < 128 block (`search_best_independent_uv_mode`, product_coding_loop.c:7466-7734, called at :9326/:9547), and `av1_get_max_uv_txsize(BLOCK_64X64, 1, 1)` is TX_32X32.

- `src/l6_pipeline/pipeline.cpp`: `chooseKeyframeChroma420<DB>` is instantiated with DB = 32. 61 candidates (13 UV modes, 7 angle deltas for the directional ones); fast loop `variancePair32x32Rect` (two-buffer VAR(32,32) over Cb/Cr via `analysis::varianceCore` on the visible chroma region) with the reference stable selection sort; full loop over the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17); predictor via `intra::buildIntraPredictorsUv` 32x32 from the reconstructed chroma edges and the decided neighbour UV modes; `getIntraUvTxType(uv, TX_32X32, 1)` folds to DCT_DCT (TX_32X32 is DCTONLY); `fwdTxfm2d32x32` -> `quantizeFp32x32` (uscan32) -> `invTxfm2dAdd32x32`; chroma reconstruction SSE << 4; cb/cr bits from `txbEstimateCoeffBits` at TX_32X32; `getIntraUvFastRate` at luma bsize BLOCK_64X64/bwidth 64/bheight 64 and the mapped luma row; `RDCOST(g.txtLambda, coeffBits + uvRate, chromaSSE << 4)`, strict <.
- Chroma availability: cfl_allowed is 0 for the 64x64 leaf (bwidth/bheight 64 > 32, rd_cost.c:483), so the UV mode symbol uses `uv_mode_cdf[0][lumaRow]`; the UV angle delta is read/written with BLOCK_64X64 (`av1_use_angle_delta` is true); the chroma top-right count is tile-limited like the luma 64x64 search: `haveTR = hasTop && (px + 64) < tileX1`, `nTR = min(32, (tileX1 - (px + 64)) / 2)`, no bottom-left (the reference `svt_aom_intra_has_top_right`/`svt_aom_intra_has_bottom_left` availability with scaled BLOCK_32X32 chroma bsize on a 64-aligned leaf).
- Partial edge 64x64 leaves score only their visible chroma region (P3-8f luma-64 convention): zero residual outside the visible region, full 32x32 transform, SSE over visible samples only, reconstruction written only in the visible region; the fast-loop variance is over the visible region only.
- `src/l6_pipeline/pipeline.cpp` emission: `encodeKeyframeGridLeaf64` runs the search after the luma choice, writes the chosen UV mode through `writeUvMode(g.w, g.fc, 0, choice.mode, chosen mode)`, writes `writeUvAngleDelta(g.w, g.fc, BLOCK_64X64, uv, angle)`, writes chroma coefficients with `writeBlockCoeffs` at TX_32X32/BLOCK_32X32 (uscan32, `uv2y(uvMode)` direction, UV-derived tx type; chroma emits no tx-type symbol), rebuilds chroma from the inverse transform over the visible region and updates `uvModeAbove`/`uvModeLeft` over the 8x8 chroma mi. 8-bit 4:4:4/4:2:2, monochrome, HBD and lossless chroma stay UV_DC_PRED; 64x64-frame artifacts use the pinned legacy path unchanged.
- Tests: `test_p4_3_keyframe_grid.cpp` generalizes `chromaTarget420` to lumaB 64 (README-style 32x32 chroma arrays, `haveTR = (blkRow == 0)` and `uvX + 32 < cw`, no bottom-left, DB 32), and the read-back oracle reads the UV mode and angle delta on every non-monochrome 8x8/16x16/64x64 leaf (cfl_allowed 0 at 64x64) and reads chroma coefficients with the `uv2y(uvMode)` direction. The P3-8j 64x64 UV_DC_PRED control is replaced by 7 P3-8k cases: 64x64 V_PRED (custom chroma base), H_PRED, PAETH_PRED, UV_V_PRED angle delta -3, a coded TX_32X32 chroma residual under a non-DC UV mode (8x8 +64 corner patch; eobsU/V > 0), UV_D45_PRED on a non-rightmost leaf (192x128 leaf 4, pinned nTR = 32), and a flat-chroma UV_DC_PRED control (128x96 leaves 0/1).
- RED evidence (`red_p3_8k_l6.log`, P3-8j pipeline + final tests): 7 cases, 1 passed / 6 failed, 758 assertions, 740 passed / 18 failed (64x64 leaves emitted UV mode 0 vs V 1/H 2/PAETH 12/D45 3; eobs 497/497, 528/528, 559/559, 365/393; angle 0 vs -3). Build log `red_p3_8k_build.log` rc 0; before/after source snapshots `pipeline_p38k_before.cpp` (474,668 B), `pipeline_p38k_after.cpp` (481,590 B), `test_p4_3_keyframe_grid_p38k_before.cpp` (58,399 B), `test_p4_3_keyframe_grid_p38k_after.cpp` (69,228 B). GREEN: `green_p3_8k_build.log` rc 0; focus 7 cases / 758 assertions (`green_p3_8k_l6_focus.log`), P3-8i/j/k 18 cases / 4,588 assertions (`green_p3_8k_l6_focus_all.log`), full l6 627/627 cases / 1,504,396 assertions (`l6_after_p3_8k.log`).
- Named artifact re-baseline (`regen_p3_8k_artifacts.py` / `.log`; old = P3-8j CLI `av1_gpu_cli_p3_8j.exe`, new = P3-8k CLI `av1_gpu_cli_p3_8k.exe`, CLI sha `271F0B98217B5136D3C327D8E6F562047A689D15E694F4808B3FB627C444F88F`; committed CLI grid fixture, --qp 100): structural_keyframe_grid_128x128.obu 4,206 -> 4,107 B (sha B94D1C60... -> 0CC4BFB7...; recon sha D9937676... -> BFA8653D...), grid_192x128 6,289 -> 6,128 B (A647A0E1... -> B9AEC922...; recon 65DB6743... -> F63A9AA7...), grid_176x168 9,488 -> 9,043 B (FF3CFBFD... -> A85A6228...; recon FA0E438E... -> 153C7276...), keyframe_176x144 6,936 -> 6,802 B (90E8FAFB... -> 367EE3C5...; recon 79898ACF... -> 753BE886...), keyframe_1280x720 230,366 -> 218,908 B (2C988DC1... -> 75EA4F00...; recon 79B939E7... -> 9EAB6897...), keyframe_128x128_tiles2 4,289 -> 4,201 B (1D554863... -> 95F28F8A...; recon EC8BC705... -> 0CCF761C...), keyframe_256x128_tiles4 8,512 -> 8,513 B (E5BAED8B... -> 507C38B2...; recon B1B32A59... -> B4A280A6...). grid_128x64 is byte-identical old vs new (2,085 B, sha 1C67FFB1...; recon 12,288 B A107F969...) and stays unchanged; grid_128x64_mono, the 64x64 F0 4-frame pair, 4:4:4, 4:2:2, mono, lossless, HBD and gop 4 controls are unchanged. The old CLI reproduces every committed artifact byte-for-byte before the rewrite. Committed-decode check (`verify_p3_8k_committed_decode.log`): all 8 committed pairs decode byte-identically to their recon raw with libdav1d and libaom (8/8).
- Decoder validation (`probe_p3_8k.py`, `probe_p3_8k_run.log`; old = P3-8j CLI `av1_gpu_cli_p3_8j.exe`, new = P3-8k CLI `av1_gpu_cli_p3_8k.exe`; 31 cases plus 2 determinism re-checks, `cases=31 failed=0 ALL_OK=True`, `PROBE_OK=True`): both decoders == recon on every case; chrV64_C420 OBU 3,620 -> 3,475 B, target chroma SSE 1,120 -> 0; chrH64_C420 3,565 -> 3,474 B, SSE 1,504 -> 0; chrPAETH64_C420 3,884 -> 3,474 B, SSE 31,027 -> 0; chrV/H/PAETH (8x8 targets), chrH16/chrPAETH16 (16x16 targets unchanged, old SSE already 0), grid72x72, grid80x72/80x64/80x80 unchanged; 64x64-leaf grids change (grid128x64 4,139 -> 4,141 B, grid128x128 8,393 -> 8,197 B, grid192x128 12,595 -> 12,271 B, grid176x168 18,926 -> 18,056 B, grid256x128 16,768 -> 16,417 B, grid176x144 13,841 -> 13,581 B, grid1280x720 461,750 -> 439,200 B); 4:4:4/4:2:2, mono, lossless, C420p10/p12 and low-delay P gop 4 controls byte-identical; determinism re-checks chrH64 3,474 B and grid128x128 8,197 B.
- Gates: Release CTest 25/25 in 313.49 s (`ctest_release_p3_8k.log`); Debug ASan CTest 25/25 in 2056.76 s (`ctest_asan_p3_8k.log`; pre-existing `golden_gen` link errors in `asan_build_p3_8k.log`, ctest rc 0); GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9BC`, `gate_out_p3_8k.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8k.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8k.log`); proof part 3 936 cases / 574.1 s, part 4 1,392 cases / 857.4 s, 0 failures (`size3_run_p3_8k.log`, `size4_run_p3_8k.log`); l16 458/458 (7,402,982), l17 205/205 (167,885), l15 312/312 (31,611), l8 68/68 (11,585), l19 84/84 (187,244), `av1_cli_tests` 79/79 (927,092); 16 legacy probes 16/16 ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

Limits: independent chroma UV mode search runs on the 8-bit 4:2:0 keyframe 8x8, 16x16 and 64x64 lossy leaves. CFL is not searched (the reference tests UV_CFL_PRED in the full loop and emits it when it wins; when CFL does not win the final UV mode is the independent best_uv_mode[luma row], which these slices emit). 8-bit 4:4:4/4:2:2, HBD (10/12-bit) and lossless leaves keep UV_DC_PRED, and 64x64-frame streams use the pinned legacy path unchanged. Chroma rate and distortion are not part of the luma mode choice, and the UV coefficient-bit estimate uses the frame-start default tables with zero skip/dc-sign contexts. Partial edge 64x64 leaves use the visible-region cost convention of P3-8f.

## CFL chroma search on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves (P3-8l) (2027-01-01)

P3-8i/P3-8j/P3-8k ported the reference independent chroma search to the 8-bit 4:2:0 keyframe 8x8, 16x16 and 64x64 lossy leaves; P3-8l adds the other chroma candidate the reference full loop tests: CFL (`UV_CFL_PRED`), on the 8x8 and 16x16 leaves where `cfl_allowed` is 1 (`rd_cost.c:483`; the 64x64 leaf has `cfl_allowed = 0` and is untouched).

- `src/l7_entropy/entropy.{h,cpp}`: the CFL alpha CDFs and symbol pair. `cfl_sign_cdf[CDF_SIZE(CFL_JOINT_SIGNS)]` (8 symbols) and `cfl_alpha_cdf[CFL_ALPHA_CONTEXTS][CDF_SIZE(CFL_ALPHABET_SIZE)]` (6 contexts x 16 symbols), defaults verbatim from `cabac_context_model.c:335-346`, installed by `initDefaultEcFrameContext` (`COPY_CDF :790-791`), counter reset in `resetEcFrameContextCounters` (`RESET_CDF_COUNTER :2057-2058`), compared in `ecFrameCdfsEqual`; the `CFL_*` macros (`definitions.h:1112-1135`) use the same token sequences as the l16 `rate_est.h` copies so both headers can be included in either order. `writeCflAlphas` (`entropy_coding.c:1060-1072`): joint sign on `cfl_sign_cdf`, then U magnitude `CFL_IDX_U(idx)` on `cfl_alpha_cdf[CFL_CONTEXT_U(joint_sign)]` only when the U sign is nonzero, then V. `readCflAlphas` (`aom decodemv.c:150-176`, called at `:826-828` only when `uv_mode == UV_CFL_PRED`): inverse, producing `*joint_sign` and the combined `(u << 4) | v` index.
- `src/l6_pipeline/pipeline.cpp`: inside `chooseKeyframeChroma420<DB>` after the independent search, `if constexpr (DB == 4 || DB == 8)` and a luma reconstruction is available. AC component: `mdc::cflLumaSubsampling420Lbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB)` (4:2:0 luma subsampling) then `mdc::subtractAverage(acQ3, DB, DB, (DB*DB)>>1, 2*log2db)` (Q3, `intra_prediction.c:421-477`). DC base: `predict(cands[0], dcPred)` (the leaf's DC predictor). Per-plane evaluation: `mdc::cflPredictLbd(acQ3, dcPred[comp], DB, cflPred, DB, alphaQ3, 8, DB, DB)`, residual against the chroma source, `fwdTxfm2d4x4`/`fwdTxfm2d8x8` + `quantizeFp4x4`/`quantizeFp8x8` (lscan4/uscan8) + `invTxfm2dAdd4x4`/`invTxfm2dAdd8x8` with DCT_DCT (`product_coding_loop.c:3750`), reconstruction SSE, and `txbEstimateCoeffBits` cb/cr bits with `kComponentChromaCb`/`kComponentChromaCr`, a zeroed `cflLevels` buffer, a zeroed `cflCoeffCtx` buffer and the same context settings as the independent loop (zero skip/dc-sign contexts, frame-start default tables, no CDF update).
- Alpha search (mirrors `md_cfl_rd_pick_alpha`, `product_coding_loop.c:3500-3631`, with the `av1_cost_calc_cfl` cost shape `:3327-3488`): `modeRd = RDCOST(lambda, me.intraUvModeFacBits[1][lumaRow][UV_CFL_PRED], 0)`; per-plane zero-alpha initialization over the other plane's nonzero signs; plane x sign (NEG 1, POS 2) x c = 0..15 with `alpha = +-(c + 1)`, early exit `if (c > 2 && progress < c) break` (itr_th = 2; allintra ENC_MR cfl_level 1, `enc_mode_config.c:6469-6472`); per candidate `thisRd = RDCOST(lambda, ev.bits + me.cflAlphaFacBits[js][plane][c], ev.sse << 4)` and `total = thisRd + modeRd + bestRdUv[js][1-plane]`; best joint sign and per-plane magnitudes `bestC[js][plane]`. Final both-plane evaluation at `mdc::cflIdxToAlpha(alphaIdx, bestJointSign, 0/1)`; `uvRateCfl = getIntraUvFastRate(&me, f, lumaBsize, lumaB, lumaB, px, py, true, 0, 0)` with `f.uvMode = UV_CFL_PRED`, `f.cflAlphaSigns`, `f.cflAlphaIdx`, `angleDelta = 0`; `cflCost = RDCOST(lambda, cflBits + uvRateCfl, cflDist << 4)`. `check_best_indepedant_cfl` (`:3850-3958`): the independent winner keeps the leaf only when strictly cheaper (`bestCost < cflCost`); ties select CFL.
- Emission (`encodeKeyframeGridLeaf16` / `encodeKeyframeGridLeaf8`): the leaf's luma reconstruction is now computed before the chroma search (same inverse transform, moved earlier) and reused for the luma write-back; inside `if (chromaChosen)` right after `writeUvMode`, `if (chroma.uvMode == UV_CFL_PRED) writeCflAlphas(g.w, g.fc, chroma.cflAlphaIdx, chroma.cflAlphaSigns)`; `writeUvAngleDelta` is gated on `uv2y(chroma_mode)` so UV_CFL_PRED (= DC_PRED) writes no angle symbol; chroma coefficients use the existing `uv2y(UV_CFL_PRED) = DC_PRED` direction and the CFL residual (DCT_DCT), and chroma recon comes from the inverse transform.
- Unchanged: the 64x64 leaf (`DB == 32`, `cfl_allowed = 0`), 8-bit 4:4:4/4:2:2, monochrome, lossless, HBD (10/12-bit) and the legacy 64x64-frame path.
- Tests: `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` adds 6 P3-8l cases and the CFL oracle. `CflTarget420`/`cflTarget420`: base chroma planes are flat 128 (DC predictor 128); the target leaf's luma is overridden by `cflLumaTile420` (a 2D DCT (1,1) cosine bump), the CFL AC input is derived independently (`subsampling 2x2 sum << 1` then average subtraction), and the target chroma is the exact CFL prediction `clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6))` at `(alphaU, alphaV)`; expected joint sign `signU*3 + signV - 1` and index `(magU << 4) | magV` with `mag = 0` for alpha 0 and `|alpha| - 1` otherwise. The read-back oracle reads `readCflAlphas` right after `readUvMode` whenever the decoded mode is UV_CFL_PRED (`cflSigns`/`cflIdx` are -1 when no CFL symbols were read). Cases: 16x16 CFL with searched alphas U +4/V -3 -> joint sign 6, index 0x32, zero eobs, recon equals the target; 16x16 zero-sign U plane with V +4 -> sign 1, index 0x03 (the U magnitude symbol is omitted), U recon flat 128; 8x8 CFL U +3/V +2 -> sign 7, index 0x21, zero eobs; 16x16 coded residual under CFL (a +40 patch on the top-left 4x4 of the 8x8 chroma block) using DCT_DCT chroma transforms, CFL winner, non-negative sign/index, eobsU/V > 0; flat chroma with luma AC keeps the independent UV_DC_PRED winner (cfl signs/idx -1); 64x64 leaf never selects CFL even for a CFL-like chroma target (independent winner, cfl signs/idx -1). The P3-8j filter-intra fixture now selects UV_CFL_PRED: CFL cost 2,421,575 < independent 2,969,699; simulating the old DC UV row gave CFL cost 2,373,439 < independent 3,099,957, the same CFL winner, so the renamed test asserts UV_CFL_PRED with CFL read-back and eobsU/V > 0 but no longer discriminates the mapped UV row.
- `src/l7_entropy/tests/test_entropy.cpp`: new CFL alpha case (round-trip of several joint sign/index pairs through `writeCflAlphas`/`readCflAlphas` including zero-sign planes, default CDF values, CDF counter reset and context rows; 1 case, 52 assertions).
- RED evidence: entropy `red_p3_8l_entropy_build.log` (compile error: `'cfl_alpha_cdf': is not a member of 'entropy::EcFrameContext'`, `'cfl_sign_cdf'`); l6 `red_p3_8l_l6.log` (P3-8k pipeline + final tests): 6 cases, 2 passed / 4 failed, 922 assertions, 828 passed / 94 failed (old pipeline emitted UV_DC_PRED mode 0 on the 16x16 and 8x8 leaves; cfl signs/idx -1; nonzero independent eobs on the flat-chroma targets). Build log `red_p3_8l_build.log` rc 0; before/after snapshots in `build/n2_ref_probe` (`pipeline_p38l_before.cpp`, `test_p4_3_keyframe_grid_p38l_before.cpp`, `entropy_p38l_before.{h,cpp}`, `test_entropy_p38l_before.cpp`). GREEN: `green_p3_8l_entropy_build.log` / `green_p3_8l_entropy_focus.log` (1 case, 52 assertions); `l7_after_p3_8l.log` 156/156, 109,012; `green_p3_8l_build.log` rc 0; `green_p3_8l_focus.log` 6 cases / 1,217 assertions; `green_p3_8l_focus_all.log` P3-8*/P4-3* 67 cases / 279,153 assertions; `l6_after_p3_8l.log` full l6 633/633 cases / 1,505,617 assertions.
- Named artifact re-baseline (`regen_p3_8l_artifacts.py` / `.log`; old = P3-8k CLI `av1_gpu_cli_p3_8k.exe`, new = P3-8l CLI `av1_gpu_cli_p3_8l.exe`, sha `BD61CE7CDC864D71A23BEEB1E913EE5BE3881080FBE4F29A616CD6C13DC532C3`; committed CLI grid fixture, --qp 100; old CLI reproduces every committed artifact byte-for-byte first): only 2 of the 8 committed grid pairs change. `structural_keyframe_176x144.obu` 6,802 -> 6,802 B (sha 367EE3C5E7C25A5D2D0487A266C13FFE1299F39CFD68FB2565D75C98BCD8138F -> 642BC861983070C8AD10A83F1230B0913E1A8D03011B3A49C7F249CAA257E1B2; recon 38,016 B sha 753BE886D1398F856520841C32DB30E8B120E03D66C5978C0D2A6465294CECFB -> 992654C14D75CAB3F9FF86DEB177E9025FF0A6CF26247ADB51D0D6069552C948); `structural_keyframe_1280x720.obu` 218,908 -> 218,892 B (sha 75EA4F009A53D86552AF1A70F80EE81E724F984479A6C8C6E0AB54FA67F81146 -> D51045161943E14C9A58E2E43F34A922EAA70DEB1BC3B15C194AB0C6D7FA03B0; recon 1,382,400 B sha 9EAB68975D076E21775C44D4B01325CC56DA7B85417D23C0841C1E6158323E42 -> 46CAB8F9EA816A495246B77222EFBCD11B416429186D682E71BC1BA0DDDA0D65). Byte-identical old vs new and therefore unchanged: structural_keyframe_grid_128x64.obu (2,085 B, sha 1C67FFB1...; recon 12,288 B A107F969...), grid_128x128 (4,107 B, 0CC4BFB7...; recon 24,576 B BFA8653D...), grid_192x128 (6,128 B, B9AEC922...; recon 36,864 B F63A9AA7...), grid_176x168 (9,043 B, A85A6228...; recon 44,352 B 153C7276...), keyframe_128x128_tiles2 (4,201 B) and keyframe_256x128_tiles4 (8,513 B). Committed-decode check (`verify_p3_8l_committed_decode.log`): all 8 committed grid pairs decode byte-identically to their recon raw with libdav1d and libaom (8/8).
- Decoder validation (`probe_p3_8l.py`, `probe_p3_8l_run.log`; old = P3-8k CLI `av1_gpu_cli_p3_8k.exe`, new = P3-8l CLI `av1_gpu_cli_p3_8l.exe`; 28 cases plus 2 determinism re-checks, `cases=28 failed=0 ALL_OK=True`, `PROBE_OK=True`): both decoders == recon on every case. CFL targets: cfl16_31_C420 OBU 1,271 -> 1,265 B, target chroma SSE 72 -> 0; cfl16_zeroU_C420 1,268 -> 1,266 B, SSE 41 -> 0; cfl8_31_C420 541 -> 538 B, SSE 8 -> 0; cfl16_patch_C420 1,290 -> 1,289 B, SSE 567 -> 576 (the coded patch changes the R-D alpha choice; CFL still wins). cfl64_ctrl_C420 byte-identical (1,145 B, SSE 236). Natural fixtures: grid72x72 2,587 -> 2,589 B, grid128x96 5,958 -> 5,956 B, grid80x72 2,773 -> 2,772 B, grid80x64 2,547 -> 2,547 B (bytes differ), grid80x80 3,120 -> 3,118 B, grid176x144 13,581 -> 13,581 B (bytes differ), grid1280x720 439,200 -> 439,179 B; grid128x64 (4,141 B), grid128x128 (8,197 B), grid192x128 (12,271 B), grid256x128 (16,417 B) and grid176x168 (18,056 B) unchanged. Controls byte-identical: C444 (72x72, 128x96), C422 (72x72, 128x96), Cmono (72x72, 128x96), lossless (72x72, 128x96), C420p10, C420p12, low-delay P gop 4. Determinism re-checks: cfl16_31 1,265 B, cfl8_31 538 B.
- Gates: Release CTest 25/25 in 334.32 s (`ctest_release_p3_8l.log`); Debug ASan CTest 25/25 in 2070.39 s (`ctest_asan_p3_8l.log`; pre-existing `golden_gen` link errors in `asan_build_p3_8l.log`, ctest rc 0); GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`, `gate_out_p3_8l.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8l.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8l.log`); the matrix doc refresh regenerates every row against the P3-8l CLI and also corrects CLI rows that were stale in the committed doc (pre-P3-8k outputs): B-19 keyframe_1280x720 218,908 -> 218,892 B; B-20/B-21/B-22 CLI tiles2 4,201 B, tiles4 8,513 B, tiles2 IVF 4,245 B with artifact-identical structural tiles (committed doc had 4,289 / 8,512 / 4,333 and 'artifact-identical: no'); B-33 deblock_176x144 7,599 B, B-34 rc_320x240 40,354 B, B-35 rc_f0_4 161,188 B, B-36 cdef_128 4,815 B, B-39 rest_64 1,291 -> 1,292 B and B-40 rest_full 1,294 -> 1,295 B (previous committed values 7,986 / 41,740 / 166,559 / 4,899 / 1,291 / 1,294 B); proof part 3 936 cases / 572.6 s, part 4 1,392 cases / 850.7 s, 0 failures (`size3_run_p3_8l.log`, `size4_run_p3_8l.log`); l7 156/156 (109,012), l16 458/458 (7,402,982), l17 205/205 (167,885), l15 312/312 (31,611), l8 68/68 (11,585), l19 84/84 (187,244), `av1_cli_tests` 79/79 (927,076); 16 legacy probes 16/16 ALL_OK; GM/IFS probes 42/30/22/5 ALL_OK.

Limits: CFL chroma search runs on the 8-bit 4:2:0 keyframe 8x8 and 16x16 lossy leaves only. The 64x64 leaf has cfl_allowed = 0 and keeps independent chroma only; 8-bit 4:4:4/4:2:2, HBD (10/12-bit), lossless and the legacy 64x64-frame path stay CFL-free. The CFL cost estimate uses the frame-start default coefficient tables with zero skip/dc-sign contexts and no CDF update during the search (same estimate convention as the independent search), while the emitted symbols adapt the real frame CDFs. The P3-8j filter-intra fixture now selects CFL and no longer discriminates the mapped UV row (simulating the old DC row yields the same CFL winner); the mapped row still feeds the CFL mode/alpha rate. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.

## Independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 16x16 lossy leaves (P3-8m) (2027-01-01)

P3-8i/P3-8j/P3-8k ported the reference independent chroma search to the 8-bit 4:2:0 keyframe 8x8, 16x16 and 64x64 lossy leaves, and P3-8l added CFL for the 8-bit 8x8/16x16 leaves. P3-8m ports the independent search to the HBD (10/12-bit) 4:2:0 16x16 leaf (8x8 chroma block, TX_8X8), the HBD analog of P3-8j. SVT-AV1's chroma geometry is 4:2:0-only (`blk_geom[].bsize_uv = get_plane_block_size(bsize, 1, 1)`, utility.c:271; the entropy and TX-size calls hardcode (1, 1)), and its CFL path is 4:2:0 LBD-only (`svt_cfl_luma_subsampling_420_lbd_c`), so independent chroma search on 4:4:4/4:2:2 and CFL on HBD are not reference-parity targets for this slice; both stay named deviations.

- `src/l6_pipeline/pipeline.cpp`: new `KeyframeChromaChoiceHb` (uvMode, angle, txType, eobU/eobV, qcU/dqU/qcV/dqV, predU/predV) and `chooseKeyframeChroma420Hb(me, lambda, qt, scan8, srcU, srcV, reconU, reconV, cw, ch, width, height, px, py, lumaRow, bd, aboveUv, leftUv, out)`, placed next to `keyframeHbdGeometryValid`. Candidate set: the 13 UV modes (UV_DC_PRED..UV_PAETH_PRED) with the 7 angle deltas for the directional ones (UV_V_PRED..UV_D67_PRED; 61 candidates), the same list as the 8-bit search. Fast loop: `analysis::temporal::highbd10Var8x8` (header `temporal_filter.h`; the `fn_ptr->vf_hbd_10` target `svt_aom_highbd_10_variance8x8_c`, svt_psnr.c:146-163: sse = (sseLong+8)>>4, sum = (sumLong+2)>>2, var = sse - sum*sum/64, clamp >= 0) over packed 8x8 Cb and Cr buffers, summed; then the reference stable selection sort (strict <). Full loop: the 16 lowest-SAD candidates plus UV_DC_PRED when it is absent (17); per candidate: `intra::buildIntraPredictorsHigh(pred, 8, uv2y(uv), angle, 8, 8, al, above, nTop, nTR, left, nLeft, nBL, nctx, -1, false, bd)` from the reconstructed chroma edges, `nctx.aboveMode`/`leftMode` = uv2y(aboveUv/leftUv), `nTop = nLeft = 8` when available and `nTR`/`nBL` = 8 when `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx(px, py, 16, 0, 0, width, height) > 0`, clamped to the frame edge (`min(8, cw - (uvX + 8))` / `min(8, ch - (uvY + 8))` per reconintra.c:1739-1754, :1804-1820; P3-8m omitted the clamp and P3-8n fixes it forward); `txTypeInt = l16_rdo::getIntraUvTxType(uv, TX_8X8, 1)`; `TxfmParamHb` {txType tt, TX_8X8, lossless 0, bd, isHbd 1, eob 0}; `highbdFwdTxfmHb(res, cb, 8, tp)` -> `quantizeFpHb(cb, qt, scan8, 64, 0, qc[comp], dq[comp], &eob[comp])` -> `invTxfm2dAddHb(dq[comp], blk, 8, TX_8X8, tt, bd)` on Cb and Cr; chroma reconstruction SSE << 4; `txbEstimateCoeffBits` cb/cr bits (component chroma, TX_8X8, txSizeUv TX_8X8, txTypeUv txTypeInt, reducedTxSet true, zero skip/dc-sign contexts, frame-start default rate tables); `getIntraUvFastRate(&me, f, BLOCK_16X16, 16, 16, px, py, false, 0, 0)` with `f.mode = lumaRow`, `f.uvMode = uv`, `f.angleDelta = {0, angle}`, filter-intra mode 5; `RDCOST(txtLambda, tout.cb + tout.cr + uvRate, sse << 4)` with the HBD keyframe full lambda (`keyframeHbdLambda(qindex)` = computeRdMult at kEbTenBit * 16), strict < in full-loop order.
- Wiring and emission (`encodeFrameKeyframeGridHbd10Q`): per-chroma-mi `uvModeAbove`/`uvModeLeft` arrays (default UV_DC_PRED). The lossy `leaf16` computes the chroma choice before the emission block when `!monochrome && !chroma444 && !chroma422 && txtTables` (luma mode = the chosen luma mode; above/left UV modes from the arrays at the leaf's chroma mi origin), writes `writeUvMode(cfl_allowed = 1, choice.mode, chromaChosen ? uvMode : UV_DC_PRED)` and, when chosen, `writeUvAngleDelta(BLOCK_16X16, uvMode, angle)` right after the UV mode (the luma mode/angle and filter-intra pair are written around it in the existing order). In the 4:2:0 branch, a chosen winner updates `uvModeAbove`/`uvModeLeft` over the 2x2 chroma mi, writes chroma coefficients with `writeBlockCoeffs(writer, fc, cna, qc, scan8, TX_8X8, BLOCK_8X8, eob, uvmiRow, uvmiCol, 1, uv2y(uvMode), COMPONENT_CHROMA, static_cast<TxType>(txType), qindex, 0, chromaMiCols, chromaMiRows)` and writes recon from `chroma.predU/V`; the existing UV_DC_PRED fallback (arrays reset to UV_DC_PRED) stays for the non-chosen path.
- Unchanged: HBD 64x64 and 8x8 4:2:0 leaves (UV_DC_PRED), HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths and the legacy 64x64 path. CFL is not searched on HBD (no HBD CFL kernels; UV_CFL_PRED is not in the candidate list and no CFL alphas are written), named deviation.
- Tests: `src/l6_pipeline/tests/test_p4_10_hbd.cpp` adds 8 P3-8m cases and the HBD 4:2:0 chroma oracle. `readHbdChromaTile(tile, fc, W, H, expectedLeaves)` is a new independent l7 read-back: forced tree (64 -> 16 -> 8), partition/skip, luma mode/angle, UV mode (`readUvMode` with cfl_allowed 0 at 64x64 and 1 otherwise, reading `readCflAlphas` when UV_CFL_PRED decodes), UV angle delta (`readUvAngleDelta`; angle = raw - MAX_ANGLE_DELTA), filter-intra, luma block coefficients (TX_64X64/TX_16X16/TX_8X8 / scan32/16/8), chroma block coefficients U then V (TX_32X32/TX_8X8/TX_4X4 at the `uv2y(uvMode)` direction, scan32/scan8/scan4), full CDF equality (`ecFrameCdfsEqual`) and the tell bound. `hbdChromaTarget420` builds the exact HBD independent predictor from a first walk: default Y/U/V patterns ((c*7+r*11+64)&1023, (c*13+r*5+200)&1023, V = maxv - U) shifted to bd, the luma 8x8/16x16 availability bitmaps (kTr16/kBl16), chroma edges and neighbour UV modes from the first pass, the predictor at `(uvMode, angle)`, an optional corner delta scaled by bd-10, and leaves the neighbour blocks unchanged; `hbdChromaVBase` is the P3-8j vertical fixture scaled to bd (80/800 alternating above row, 800 left column, 400 above-left, 480 elsewhere); `hbdLeafIndexAt420` is the forced-tree leaf locator; `Run` now stores `fc` (set by `runTiles`). Cases: 10-bit V_PRED with the custom base (UV_V_PRED, angle 0, eobs 0, target recon diff 0), 10-bit H_PRED (angle 0, eobs 0), 10-bit PAETH_PRED (angle 0, eobs 0), 10-bit UV_V_PRED angle +3 (angle 3, eobs 0), 10-bit coded TX_8X8 chroma residual (V target +192 corner delta: non-DC UV mode, eobsU/V > 0), flat-chroma control (UV_DC_PRED, angle 0, eobs 0), 64x64 control (all four leaves UV_DC_PRED, angle 0, recon == committed keyframe_10bit_128_recon.raw), 12-bit V_PRED with the scaled custom base (UV_V_PRED, angle 0, eobs 0).
- RED evidence: `red_p3_8m_l6.log` (P3-8l pipeline + final tests): 8 cases, 2 passed / 6 failed, 734 assertions, 716 passed / 18 failed (old pipeline emitted UV mode 0 / angle 0 on the 16x16 leaves and the target eobs were nonzero; the two passing cases are the flat-chroma and 64x64 controls). Angle-fixture finding: with target angle -3 at 10-bit the zero-distortion candidate is not the RD winner (sse 0 with 11,700 bits, RD cost 11,990,306 vs angle -1 with sse 1,032, 8,619 bits, cost 10,946,395): the angle symbol rate outweighs the 1,032 SSE. Probing target angles -3..+3 selects +3 (UV_V_PRED, angle 3, eobs 0/0), so the fixture uses +3. GREEN: `green_p3_8m_focus.log` 8 cases / 734 assertions; `l6_after_p3_8m.log` full l6 641/641 cases / 1,506,351 assertions (was 633/633, 1,505,617); l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), `av1_cli_tests` 79/79 (927,076).
- Generated-stream validation (`probe_p3_8m.py`, `probe_p3_8m.log`; old = P3-8l CLI `av1_gpu_cli_p3_8l.exe`, new = P3-8m CLI `av1_gpu_cli_p3_8m.exe` sha `08A5D693E6FE8E9B...`; 18 cases plus 3 determinism re-checks, `cases=18 failed=0 ALL_OK=True`, `PROBE_OK=True`): both libdav1d and libaom-av1 decode == recon on every case. HBD chroma targets: chrH16_C420p10 OBU 3,077 -> 2,993 B, target chroma SSE 5,960 -> 0; chrPAETH16_C420p10 3,078 -> 2,993 B, SSE 11,582 -> 0; chrH16_C420p12 3,154 -> 3,088 B, SSE 61,952 -> 0. Natural fixtures changed: grid128x96_C420p10 6,160 -> 5,995 B, grid80x72_C420p10 2,824 -> 2,805 B, grid80x80_C420p10 3,225 -> 3,153 B, grid176x144_C420p10 14,047 -> 13,896 B, grid128x96_C420p12 6,291 -> 6,219 B; luma SSE unchanged in every case. Controls byte-identical old vs new: grid128x128_C420p10 (8,442 B), grid128x128_C420p12 (8,498 B), grid128x64_C420p10 (4,183 B), grid72x72_C420p10 (2,602 B), grid72x72_C420p12 (2,698 B), grid128x96_C444p10 (17,685 B), grid128x96_C422p10 (9,576 B), grid128x96_Cmono10 (2,660 B), lossless 128x96_C420p10 (24,244 B), 8-bit grid128x96_C420 (5,956 B). Determinism re-checks: chrH16_C420p10 2,993 B, grid128x96_C420p10 5,995 B, grid128x96_C420p12 6,219 B. The committed 128x128 10-bit CLI .obu is byte-identical to structural_keyframe_10bit_128.obu (2,898 B) and its recon raw to keyframe_10bit_128_recon.raw (49,152 B); no committed artifact changed.
- Gates: Release CTest 25/25 in 312.13 s (`ctest_release_p3_8m.log`); Debug ASan CTest 25/25 in 2040.99 s (`ctest_asan_p3_8m.log`; pre-existing `golden_gen` link errors in `asan_build_p3_8m.log`, ctest rc 0); GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`, `out_gate_p3_8m.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8m.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8m.log`), matrix doc unchanged; proof part 3 936 cases / 598.9 s, part 4 1,392 cases / 890.9 s, 0 failures (`size3_run_p3_8m.log`, `size4_run_p3_8m.log`); 16 legacy probes 16/16 ALL_OK (`probes_after_p3_8m.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8m.log`).

Limits: independent chroma UV mode search on HBD runs on the 4:2:0 keyframe 16x16 lossy leaf only. HBD 64x64 and 8x8 4:2:0 leaves, HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths and the legacy 64x64-frame path keep UV_DC_PRED; CFL is not searched on HBD (no HBD CFL kernels; UV_CFL_PRED is not a candidate and no CFL alphas are written). The HBD chroma cost estimate uses the frame-start default rate tables with zero skip/dc-sign contexts and no live-CDF update during the search, while the emitted symbols adapt the real frame CDFs; chroma rate/distortion is not part of the luma mode choice. The 10-bit RD cost can prefer a different angle delta than the zero-distortion target. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.

## Independent chroma UV mode search on the HBD (10/12-bit) 4:2:0 keyframe 8x8 lossy leaves (P3-8n) (2027-01-01)

P3-8i/P3-8j/P3-8k ported the reference independent chroma search to the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves, P3-8l added CFL on the 8-bit 8x8/16x16 leaves, and P3-8m ported the independent search to the HBD 4:2:0 16x16 leaf (8x8 chroma, TX_8X8). P3-8n ports it to the HBD 4:2:0 8x8 leaf (4x4 chroma, TX_4X4), the HBD analog of P3-8i. Decoder validation of this slice also exposed two P3-8m fidelity defects that are fixed forward: the HBD 16x16-leaf search never clamped its top-right/bottom-left chroma reference counts to the frame edge (partial right-edge superblock columns 88x72/72x88 read past the above row; its 88x72 recon disagreed with libdav1d/libaom in 827 of 19,008 16-bit samples (old 72x88 matched at 0; the pre-clamp new search disagreed in 733/66 of 19,008)), and it passed the filter-intra symbol row (DC_PRED) instead of the mapped `fimode_to_intramode[fi]` row to the UV fast-rate estimate.

- `src/l9_analysis/temporal_filter.{h,cpp}`: new `analysis::temporal::highbd10Var4x4`, the reference's `HIGHBD_VAR(4, 4)` instance (svt_psnr.c:180; the `fn_ptr->vf_hbd_10` target `svt_aom_highbd_10_variance4x4_c`). It reuses `highbd10VarCore` and the same ROUND_POWER_OF_TWO dispatch as the other instances: `*sse = (sseLong + 8) >> 4`, `sum = (sumLong + 2) >> 2`, `var = sse - sum*sum/16`, clamp at 0. `src/l9_analysis/tests/test_temporal.cpp`: new `l9 temporal highbd10Var4x4 instance` (mixed rows, all-zero, constant +5 offset; stride-8 poison; oracle recomputation; 1 case / 8 assertions).
- `src/l6_pipeline/pipeline.cpp`: new `KeyframeChromaChoiceHb4` (uvMode, angle, txType, eobU/eobV, qcU/dqU/qcV/dqV, predU/predV, 4x4 buffers) and `chooseKeyframeChroma420Hb4(me, lambda, qt, scan4, srcU, srcV, reconU, reconV, cw, ch, width, height, px, py, lumaRow, bd, aboveUv, leftUv, out)` after `chooseKeyframeChroma420Hb`. Candidate set: the 13 UV modes with the 7 angle deltas for UV_V_PRED..UV_D67_PRED (61 candidates). Fast loop: `highbd10Var4x4` over packed 4x4 Cb and Cr buffers (stride 4), summed, then the reference stable selection sort (strict <). Full loop: the 16 lowest-SAD candidates plus UV_DC_PRED when absent (17); per candidate: `intra::buildIntraPredictorsHigh(pred, 4, uv2y(uv), angle, 4, 4, al, above, nTop, nTR, left, nLeft, nBL, nctx, -1, false, bd)` from the reconstructed chroma edges, `nctx.aboveMode`/`leftMode` = uv2y(aboveUv/leftUv), `nTop = nLeft = 4` when available and `nTR = min(4, cw - (uvX + 4))` / `nBL = min(4, ch - (uvY + 4))` when `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx(px, py, 8, 0, 0, width, height) > 0`; `txTypeInt = getIntraUvTxType(uv, TX_4X4, 1)`; `transforms::fwdTxfm2d4x4N2(res, cb, 4, tt, bd)` -> `quantizeFpHb(cb, qt, scan4, 16, 0, qc[comp], dq[comp], &eob[comp])` -> `invTxfm2dAddHb(dq[comp], blk, 4, TX_4X4, tt, bd)` on Cb and Cr; chroma reconstruction SSE << 4; `txbEstimateCoeffBits` cb/cr bits (component chroma, TX_4X4, txSizeUv TX_4X4, txTypeUv txTypeInt, reducedTxSet true, zero skip/dc-sign contexts, frame-start default rate tables); `getIntraUvFastRate(&me, f, BLOCK_8X8, 8, 8, px, py, false, 0, 0)` with `f.mode = lumaRow` (the reference best_uv_mode row), `f.uvMode = uv`, `f.angleDelta = {0, angle}`, filter-intra mode 5; `RDCOST(txtLambda, tout.cb + tout.cr + uvRate, sse << 4)` with the HBD keyframe full lambda (`keyframeHbdLambda(qindex)`), strict < in full-loop order.
- Wiring and emission (`encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8`): before the luma emission block the leaf computes the chroma choice when `!monochrome && !chroma444 && !chroma422 && txtTables`; above/left UV modes come from the per-chroma-mi `uvModeAbove[(px / 2) / 4]` / `uvModeLeft[(py / 2) / 4]` (default UV_DC_PRED); the fast-rate luma row is `uvRow = (choice.filterIntra != FILTER_INTRA_MODES) ? l16_rdo::fimodeToIntraMode[choice.filterIntra] : choice.mode`. Emission writes `writeUvMode(cfl_allowed = 1, choice.mode, chromaChosen ? uvMode : UV_DC_PRED)` and, when chosen, `writeUvAngleDelta(BLOCK_8X8, uvMode, angle)` right after the UV mode. In the 4:2:0 branch (`uvX = px / 2, uvY = py / 2, uvmiRow = uvY / 4, uvmiCol = uvX / 4`) a chosen winner sets `uvModeAbove[uvmiCol]`/`uvModeLeft[uvmiRow]` to the chosen mode, writes chroma `writeBlockCoeffs(writer, fc, cna, cqc, scan4, TX_4X4, BLOCK_4X4, ceob, uvmiRow, uvmiCol, 1, uv2y(uvMode), COMPONENT_CHROMA, static_cast<TxType>(chroma.txType), qindex, 0, chromaMiCols, chromaMiRows)` and writes `reconU/V` from `chroma.predU/V`, then returns; the existing UV_DC_PRED path resets both arrays to UV_DC_PRED and stays as the fallback.
- Fix-forward 1 (frame-edge clamp, P3-8m 16x16 helper + new 8x8 helper + oracle): the reference limits the chroma reference counts to the frame: `n_topright_px = clamp(xr, 0, txwpx)`, `n_bottomleft_px = clamp(yd, 0, txhpx)` with `xr = cw - (uvX + db)` and `yd = ch - (uvY + db)` (reconintra.c:1739-1754, :1804-1820). `chooseKeyframeChroma420Hb` now uses `nTR = min(8, cw - (uvX + 8))`, `nBL = min(8, ch - (uvY + 8))` (P3-8m used 8 whenever the luma table said available); `chooseKeyframeChroma420Hb4` uses the 4-pixel form; `hbdChromaTarget420` mirrors the clamp. On 88x72 (width not a multiple of 16) 16x16 leaf 4 at (64,16) has have_tr = 1 from the table but only `cw - (uvX + 8) = 44 - 40 = 4` top-right chroma pixels; the old helper read 4 pixels past the row. Measured before the fix: old P3-8m CLI on 88x72 differed from libdav1d and libaom in 827 of 19,008 16-bit samples (first at chroma U (40,12)); old 72x88 matched at 0 differences. The pre-clamp new P3-8n CLI differed in 733 of 19,008 on 88x72 (first at chroma U (39,15), the bottom-right pixel of leaf 4) and 66 of 19,008 on 72x88 (first at chroma U (32,37)). After the clamp the P3-8n CLI recon == libdav1d == libaom on both 88x72 (2,872 B) and 72x88 (3,072 B), 0 differences of 19,008 each.
- Fix-forward 2 (mapped filter-intra UV row, P3-8m 16x16 helper): `chooseKeyframeChroma420Hb` now receives `uvRow = fimodeToIntraMode[fi]` for a filter-intra winner instead of the FI symbol `choice.mode` (DC_PRED), matching mode_decision.c:3323-3327 and definitions.h:1304 and the 8-bit helper. Byte-identical old vs new on every 16x16-only/control probe case (128x96 10/12-bit, 80x80, 176x144, 128x128, 128x64, 4:4:4/4:2:2/mono/lossless/8-bit), so it is output-neutral on the probe fixtures.
- Unchanged: HBD 64x64 4:2:0 (UV_DC_PRED), HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths (their code is untouched in this slice) and the legacy 64x64 path; CFL is not searched on HBD (named deviation: no HBD CFL kernels). No committed artifact changed (128x128 10-bit CLI .obu 8,442 B identical old vs new; l6 64x64 control recon == committed keyframe_10bit_128_recon.raw).
- Tests: `src/l6_pipeline/tests/test_p4_10_hbd.cpp` adds 9 P3-8n cases and `hbdChromaVBaseAt(cw, ch, uvX, uvY, bd, bu, bv)` (generalization of `hbdChromaVBase`; `hbdChromaVBase(cw, ch, bd, ...)` now calls it with (56,40) and is unchanged). `hbdChromaTarget420` now clamps `nTR`/`nBL` to the frame edge. Cases: 10-bit 72x72 leaf 17 (64,64) V_PRED with the V base (UV_V_PRED, angle 0, eobs 0/0, 4x4 recon diff 0), H_PRED (UV_H_PRED), PAETH_PRED (UV_PAETH_PRED), coded residual under a non-DC mode (V target + vertical ramp offset row r: +64*r U, -64*r V; winner UV_SMOOTH_V_PRED, eobsU/V > 0, read-back validates TX_4X4/BLOCK_4X4 chroma coefficients, CDFs and tell), flat-chroma control (UV_DC_PRED, eobs 0/0), 12-bit V_PRED, 80x72 mixed geometry (leaf 0 64x64 UV_DC_PRED, leaf 6 at (8,64) UV_V_PRED with eobs 0/0 and recon diff 0), 10-bit 72x72 angle +3 target (UV_V_PRED, angle 3, eobs 0/0, recon diff 0), 88x72 16x16 leaf 4 at (64,16) D45 target (UV_D45_PRED, angle 0, eobs 0/0, 8x8 recon diff 0; requires the clamped `nTR = 4`). Fixture finding: with the default smooth chroma gradient a V_PRED target that PAETH matches up to rounding selects UV_PAETH_PRED (zero-ish residual with no angle-delta symbol), which is why the V fixtures use `hbdChromaVBaseAt`; the RED log's V/PAETH cases initially used the default gradient. RED: l9 compile error `'highbd10Var4x4': is not a member of 'analysis::temporal'` (`red_p3_8n_l9_build.log`); l6 `red_p3_8n_l6.log`: 7 cases, 1 passed / 6 failed, 907 assertions, 889 passed / 18 failed (old pipeline emitted UV mode 0 / angle 0, eobs 2/1, recon diffs 12/24; only the flat-chroma control passed). GREEN: `green_p3_8n_l9_focus.log` 1 case / 8 assertions; `green_p3_8n_focus.log` (P3-8m*+P3-8n*) 17 cases / 1,955 assertions; `l6_after_p3_8n.log` full l6 650/650 cases / 1,507,572 assertions (was 641/641, 1,506,351); `l9_after_p3_8n.log` 378/378, 292,340 (was 377/377, 292,332); l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), `av1_cli_tests` 79/79 (927,076).
- Generated-stream validation (`probe_p3_8n.py`, `probe_p3_8n.log`; old = P3-8m CLI `av1_gpu_cli_p3_8m.exe`, new = P3-8n CLI `av1_gpu_cli_p3_8n.exe`; 23 cases plus 4 determinism re-checks, `cases=23 failed=0 ALL_OK=True`, `PROBE_OK=True`): both libdav1d and libaom-av1 decode == recon on every new-CLI case. 8x8-leaf HBD chroma targets: chrH8_C420p10 OBU 1,304 -> 1,289 B, target chroma SSE 876 -> 0; chrPAETH8_C420p10 1,306 -> 1,289 B, SSE 1,116 -> 0; chrH8_C420p12 1,353 -> 1,348 B, SSE 400 -> 0. HBD grids with 8x8 leaves: grid72x72_C420p10 2,602 -> 2,575 B, grid72x72_C420p12 2,698 -> 2,685 B, grid80x72_C420p10 2,805 -> 2,775 B, grid88x72_C420p10 2,904 -> 2,872 B (old P3-8m CLI's 88x72 recon mismatched libdav1d/libaom in 827 of 19,008 16-bit samples; new recon matches both), grid72x88_C420p10 3,098 -> 3,072 B, grid72x64_C420p10 2,403 -> 2,390 B, grid64x72_C420p10 2,373 -> 2,345 B; luma SSE unchanged in every case. Controls byte-identical old vs new: grid128x96_C420p10 5,995 B, grid128x96_C420p12 6,219 B, grid80x80_C420p10 3,153 B, grid176x144_C420p10 13,896 B, grid128x128_C420p10 8,442 B, grid128x128_C420p12 8,498 B, grid128x64_C420p10 4,183 B, grid128x96_C444p10 17,685 B, grid128x96_C422p10 9,576 B, grid128x96_Cmono10 2,660 B, lossless 128x96_C420p10 24,244 B, 8-bit grid128x96_C420 5,956 B, 8-bit grid72x72_C420 2,589 B. Determinism re-checks: chrH8_C420p10 1,289 B, chrPAETH8_C420p10 1,289 B, grid72x72_C420p10 2,575 B, grid80x72_C420p10 2,775 B. No committed artifact changed.
- Gates: Release CTest 25/25 in 312.27 s (`ctest_release_p3_8n.log`); Debug ASan CTest 25/25 in 2064.37 s (`ctest_asan_p3_8n.log`; pre-existing `golden_gen` link errors in `asan_build_p3_8n.log`, ctest rc 0); GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`, `out_gate_p3_8n.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8n.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8n.log`), matrix doc unchanged; proof part 3 936 cases / 579.4 s, part 4 1,392 cases / 863.5 s, 0 failures (`size3_run_p3_8n.log`, `size4_run_p3_8n.log`); 16 legacy probes 16/16 ALL_OK (`probes_after_p3_8n.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8n.log`).

Limits: independent chroma UV mode search on HBD runs on the 4:2:0 keyframe 8x8 and 16x16 lossy leaves (4x4/TX_4X4 and 8x8/TX_8X8 chroma blocks). HBD 64x64 4:2:0, HBD 4:4:4/4:2:2, monochrome, lossless, all 8-bit paths (their code is untouched in this slice) and the legacy 64x64-frame path keep UV_DC_PRED; CFL is not searched on HBD (no HBD CFL kernels; UV_CFL_PRED is not a candidate and no CFL alphas are written). The HBD chroma cost estimate uses the frame-start default rate tables with zero skip/dc-sign contexts and no live-CDF update during the search, while the emitted symbols adapt the real frame CDFs; chroma rate/distortion is not part of the luma mode choice. The 10-bit RD cost can prefer a different angle delta than the zero-distortion target (the angle fixture uses +3 as in P3-8m). The 8-bit `chooseKeyframeChroma420<8>` helper (P3-8j..P3-8l) then lacked the frame-edge clamp on the top-right chroma reference count; P3-8o fixes that forward (the clamp now covers both the top-right and bottom-left chroma counts on the 8-bit 16x16 leaf: `nTR = min(DB, cw - (uvX + DB))`, `nBL = min(DB, ch - (uvY + DB))`, fixing 13 decoder-mismatching 8-bit geometries). Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.

## Frame-edge clamp on the 8-bit 4:2:0 keyframe 16x16-leaf chroma search (P3-8o) (2027-01-01)

P3-8i/P3-8j/P3-8k ported the independent chroma search to the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves and P3-8l added CFL on the 8x8/16x16 leaves. Decoder validation of the generated streams after P3-8n found that the 8-bit search's chroma reference counts were not clamped to the frame edge: on partial right/bottom superblock columns the luma availability table says `have_tr`/`have_bl` while fewer than `DB` chroma pixels remain, and the search passed `nTR = nBL = DB`, so the predictor read zero plane padding. This slice adds the reference clamp and fixes forward P3-8j..P3-8l. The affected 8-bit 4:2:0 geometry is W or H with mod 16 == 8 and mod 64 in {24, 40, 56}: a 16x16 leaf with only 8 luma (4 chroma) pixels remaining to the frame edge. Only candidates whose shifted angle `p_angle = base + 3*angleDelta` is < 90 consume top-right pixels (UV_D45_PRED and UV_D67_PRED at every delta, and UV_V_PRED with a negative angle delta); only `p_angle > 180` consumes bottom-left pixels (UV_D203_PRED at every delta). The old P3-8n CLI's 8-bit recon disagreed with both libdav1d and libaom on 13 of 39 scanned 8-bit 4:2:0 geometries (20..2,111 differing bytes; e.g., 88x72 512 of 19,008, 88x88 976 of 23,232, 88x120 2,111 of 31,680; libdav1d == libaom on every case); the new CLI agrees at 0 differing bytes on all 39 and on all 42 probe cases. No committed artifact is affected: the committed-artifact geometries (176x168, 176x144, 128x128, 192x128, 256x128, 128x64, 128x96) are byte-identical old vs new, `av1_cli_tests` 79/79 pass, and the only changed streams are the 13 previously-mismatching shapes plus 72x88 and 72x80.

- `src/l6_pipeline/pipeline.cpp`: `chooseKeyframeChroma420<DB>` now computes `nTR = haveTR ? min(DB, cw - (uvX + DB)) : 0` and `nBL = haveBL ? min(DB, ch - (uvY + DB)) : 0` for the DB=4 and DB=8 instantiations (the DB=32 branch already used the tile/frame-limited `(tileX1 - (px + 64)) / 2` count from P3-8k). Reference: `n_topright_px = clamp(xr, 0, txwpx)`, `n_bottomleft_px = clamp(yd, 0, txhpx)` with `xr = cw - (uvX + db)` and `yd = ch - (uvY + db)` (reconintra.c:1739-1754, :1804-1820); the luma availability table can say `have_tr`/`have_bl` while a partial right/bottom superblock column has fewer than `DB` chroma pixels left (e.g., 88x72 leaf 4 at (64,16): `cw = 44`, `uvX = 32`, only 4 top-right chroma pixels exist at x=40..43). Before P3-8o the 8-bit search passed `DB` top-right/bottom-left pixels and the extra ones read zero plane padding (the P3-8j..P3-8l helpers ignored the chroma clamp). The DB=8 (16x16 leaf, 8x8 chroma) case was the defect; the DB=4 (8x8 leaf) form is defensive because an 8x8-aligned frame edge leaves either 4 or 0 chroma pixels; DB=32 was already clamped. The test oracle `chromaTarget420` in `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` mirrors both clamps.
- Tests (`src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`): 2 new P3-8o cases. `P3-8o: 8-bit 88x72 16x16 leaf chroma search clamps top-right pixels to the frame edge`: leaf 4 at (64,16), 8x8 chroma at uv (32,8), target UV_D45_PRED angle 0 from the reconstructed edges (only 4 top-right chroma pixels at x=40..43 exist, `nTR = 4`); asserts UV_D45_PRED, angle 0, eobs 0/0 and 8x8 recon diff 0. `P3-8o: 8-bit 72x88 16x16 leaf chroma search clamps bottom-left pixels to the frame edge`: leaf 15 at (32,64), 8x8 chroma at uv (16,32), target UV_D203_PRED angle 0 (only 4 bottom-left chroma pixels at y=40..43 exist, `nBL = 4`); asserts UV_D203_PRED, angle 0, eobs 0/0 and 8x8 recon diff 0. `chromaTarget420` now clamps `nTR`/`nBL` the same way; existing P3-8i..P3-8l fixtures are unchanged.
- RED (`red_p3_8o_l6.log`, before the clamp): 2 cases, 0 passed / 2 failed, 922 assertions, 917 passed / 5 failed. 88x72: `uvModes[target] := 13` (checked against UV_D45_PRED = 3), eobs U/V 13/13 instead of 0/0, recon diff 105. 72x88: the mode was already UV_D203_PRED with eobs 0/0, but the recon differed in 1 pixel (the zero-padded bottom-left extension changes one predicted corner pixel).
- GREEN (`green_p3_8o_focus.log`): P3-8i..P3-8o 26 cases / 6,731 assertions. Full l6 (`l6_after_p3_8o.log`): 652/652 cases, 1,508,494 assertions (was 650/650, 1,507,572). Full l9 unchanged: 378/378, 292,340. Other suites (`suites_after_p3_8o.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), `av1_cli_tests` 79/79 (927,076).
- Generated-stream validation (`probe_p3_8o.py`, `probe_p3_8o.log`; old = P3-8n CLI `av1_gpu_cli_p3_8n.exe`, new = P3-8o CLI `av1_gpu_cli_p3_8o.exe`; 42 cases plus 4 determinism re-checks, `cases=42 failed=0 ALL_OK=True`, `PROBE_OK=True`; both libdav1d and libaom-av1 decode == recon on every new-CLI case; 13 old-baseline rows recorded as old_ok=False with old encoder rc 0): the 13 previously mismatching 8-bit 4:2:0 shapes now agree with both decoders: 88x72 512 differing bytes of 19,008 -> 0; 88x88 976 of 23,232 -> 0; 88x64 340 of 16,896 -> 0; 88x80 728 of 21,120 -> 0; 104x88 40 of 27,456 -> 0; 88x104 1,481 of 27,456 -> 0; 88x120 2,111 of 31,680 -> 0; 152x72 499 of 32,832 -> 0; 88x40 45 of 10,560 -> 0; 40x88 20 of 10,560 -> 0; 24x88 133 of 6,336 -> 0; 88x56 147 of 14,784 -> 0; 56x88 86 of 14,784 -> 0 (old mismatch = recon vs libdav1d and vs libaom; libdav1d == libaom on every scan case); 15 streams change: those 13 plus grid72x88_C420 3,092 -> 3,093 B and grid72x80_C420 2,952 -> 2,953 B (old recon matched the decoders on those two; the clamped candidate costs change the UV selection); OBU sizes of the 13: grid88x72_C420 2,873 -> 2,871 B, grid88x88_C420 3,373 -> 3,372 B, grid88x64_C420 2,646 -> 2,643 B, grid88x80_C420 3,229 -> 3,229 B, grid104x88_C420 4,008 -> 4,008 B, grid88x104_C420 4,718 -> 4,718 B, grid88x120_C420 5,066 -> 5,055 B, grid152x72_C420 5,118 -> 5,108 B, grid88x40_C420 2,400 -> 2,400 B, grid40x88_C420 1,633 -> 1,632 B, grid24x88_C420 662 -> 664 B, grid88x56_C420 2,581 -> 2,580 B, grid56x88_C420 2,759 -> 2,764 B; luma SSE unchanged in every case; controls byte-identical old vs new: 21 8-bit 4:2:0 geometries (72x72, 104x72, 120x72, 72x104, 72x136, 136x72, 96x72, 80x72, 104x64, 64x104, 64x88, 88x24, 64x72, 72x64, 128x96 5,956 B, 176x144 13,581 B, 176x168 18,056 B, 128x128 8,197 B, 192x128 12,271 B, 256x128 16,417 B, 128x64 4,141 B), 88x72 4:4:4 8,643 B / 4:2:2 4,686 B / mono 1,307 B / lossless 7,963 B / 10-bit 4:2:0 2,872 B, and 72x88 10-bit 4:2:0 3,072 B; determinism re-checks: grid88x72_C420 2,871 B, grid72x88_C420 3,093 B, grid88x88_C420 3,372 B, grid72x80_C420 2,953 B. No committed artifact changed: `av1_cli_tests` 79/79 pass (the committed grid pairs and the structural keyframe artifacts are unchanged) and the probe's committed-geometry controls are byte-identical old vs new.
- Gates: Release CTest 25/25 in 312.73 s (`ctest_release_p3_8o.log`); Debug ASan CTest 25/25 in 2019.83 s (`ctest_asan_p3_8o.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8o.log`, ctest rc 0); GATE unchanged (920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`, `out_gate_p3_8o.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8o.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8o.log`), matrix doc unchanged; proof part 3 936 cases / 585.4 s, part 4 1,392 cases / 868.3 s, 0 failures (`size3_run_p3_8o.log`, `size4_run_p3_8o.log`); 16 legacy probes 16/16 ALL_OK (`probes_after_p3_8o.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8o.log`).

Limits at P3-8o: independent chroma UV mode search on the 8-bit chain runs on the 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves and on HBD 8x8/16x16; 8-bit 4:4:4/4:2:2, HBD 4:4:4/4:2:2, monochrome, lossless and legacy stay UV_DC_PRED at P3-8o (the HBD 4:2:0 64x64 leaf is fixed forward by P3-8p; the 8-bit 4:4:4 8x8 leaf is fixed forward by P3-8q); CFL is searched only on the 8-bit 4:2:0 8x8/16x16 leaves. The HBD chroma cost estimate keeps the frame-start default rate tables with zero skip/dc-sign contexts and the 10-bit RD cost may prefer a different angle delta than the zero-distortion target. The 8-bit 64x64 leaf (DB=32) already used the tile/frame-limited top-right count (P3-8k); the 8-bit 8x8 leaf (DB=4) clamp is defensive because an 8x8-aligned frame edge leaves either 4 or 0 chroma pixels. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.

## Independent chroma UV mode search on the HBD 4:2:0 keyframe 64x64 lossy leaves (P3-8p) (2027-01-01)

P3-8m/P3-8n ported the independent chroma search to the HBD (10/12-bit) 4:2:0 keyframe 16x16 and 8x8 lossy leaves, and P3-8k did the 8-bit 64x64-leaf search. The HBD 64x64 leaves (32x32 chroma block, TX_32X32, cfl_allowed 0) still emitted UV_DC_PRED. P3-8p adds the reference independent chroma search (search_best_independent_uv_mode, product_coding_loop.c:7466-7734) to `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf64` 4:2:0 path: new `chooseKeyframeChroma420Hb32` with 61 candidates (13 UV modes, 7 angle deltas for the directional ones), a visible-region `highbd10Var32x32Rect` fast loop (same accumulation/rounding as analysis::temporal::highbd10Var32x32 over the top-left w x h window: full 32x32 for a complete leaf, visible chroma region for a partial edge leaf, the P3-8k rule), the reference stable selection sort, a full loop over the 16 lowest candidates plus UV_DC_PRED when absent, buildIntraPredictorsHigh 32x32 from the reconstructed chroma edges and above/left UV modes, getIntraUvTxType(c.uv, TX_32X32, 1) = DCT_DCT, HBD forward/quantizeFpHb(logScale 1)/inverse at TX_32X32, chroma SSE << 4, txbEstimateCoeffBits at TX_32X32, getIntraUvFastRate at BLOCK_64X64 under the leaf's luma mode, and RDCOST with the HBD keyframe lambda and strict '<'. Chroma availability: every 64x64 leaf origin is 64-aligned, so haveTR = hasTop && (px + 64) < width with nTR = min(32, (width - (px + 64)) / 2), haveBL = 0, cfl_allowed 0. Emission: writeUvMode(0, luma, chosen), writeUvAngleDelta(BLOCK_64X64), chroma writeBlockCoeffs(TX_32X32/BLOCK_32X32, scan32, uv2y(uvMode), UV-derived tx type), recon over the visible chroma region, and uvModeAbove/Left updated over the 8x8 chroma mi; the DC fallback writes UV_DC_PRED to those arrays. HBD 4:4:4/4:2:2, lossless, mono, 8-bit and legacy paths are untouched.

- `src/l6_pipeline/pipeline.cpp`: new local `highbd10Var32x32Rect` (visible-region VAR(32,32): same accumulation and rounding as analysis::temporal::highbd10Var32x32, svt_psnr.c:125-163, over the top-left w x h window; full 32x32 for a complete leaf, visible chroma region for a partial edge leaf, the P3-8k visible-region rule); new `KeyframeChromaChoiceHb32` (uvMode, angle, txType, eobU/eobV, 1024-entry qcU/dqU/qcV/dqV and predU/predV) and `chooseKeyframeChroma420Hb32`: 61 candidates (13 UV modes; 7 angle deltas for UV_V_PRED..UV_D67_PRED), fast loop highbd10Var32x32Rect over Cb/Cr with the reference stable selection sort, full loop over the 16 lowest candidates plus UV_DC_PRED when absent (17), buildIntraPredictorsHigh 32x32 from the reconstructed chroma edges and above/left UV neighbour modes, getIntraUvTxType(c.uv, TX_32X32, 1) = DCT_DCT, highbdFwdTxfmHb -> quantizeFpHb(scan32, 1024, logScale 1) -> invTxfm2dAddHb at TX_32X32, chroma SSE << 4, txbEstimateCoeffBits at TX_32X32, getIntraUvFastRate at BLOCK_64X64/bwidth 64/bheight 64 under the leaf's luma mode, RDCOST with the HBD keyframe lambda and strict '<'. Availability: haveTR = hasTop && (px + 64) < width with nTR = min(32, (width - (px + 64)) / 2), haveBL = 0, cfl_allowed 0. `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf64` runs the search on the 4:2:0 path when txtTables is set, writes writeUvMode(0, luma, chosen), writeUvAngleDelta(BLOCK_64X64), chroma writeBlockCoeffs(TX_32X32, BLOCK_32X32, scan32, uv2y(uvMode), UV-derived tx type, chroma mi origin), writes the recon over the visible chroma region, returns before the DC fallback, and updates uvModeAbove/Left over the 8x8 chroma mi (the DC fallback also writes UV_DC_PRED to those arrays). HBD 4:4:4/4:2:2, lossless, mono, 8-bit and legacy paths are untouched. TX_32X32 uses logScale 1 (av1_get_tx_scale_tab[TX_32X32] = 1; quantizeFp32x32 and the existing HBD TX_32X32 chroma paths) - a logScale 0 first attempt made the encoder recon use a different dequant scale than the decoders (both decoders agreed with each other and Y matched, chroma differed; fixed to logScale 1 before the re-baseline).
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp`: 9 new P3-8p cases: 10-bit 128x128 leaf 3 at (64,64) 32x32 chroma V_PRED copy (target UV_V_PRED angle 0, eobs 0/0, recon diff 0), H_PRED copy (UV_H_PRED), PAETH copy (UV_PAETH_PRED), angle delta +3 (UV_V_PRED angle 3, eobs 0/0), coded residual under a non-DC UV mode (8x8 +64 patch, eobs U/V > 0, TX_32X32), 12-bit V copy; D45 top-right count on 192x128 leaf 4 at (64,64) (haveTR true, nTR = 32, target UV_D45_PRED angle 0, eobs 0/0); flat 128x128 keeps UV_DC_PRED on all four 64x64 leaves with flat recon; flat 104x72 partial-edge 64x64 leaf (leaf 1 at (64,0): 40 luma / 20 chroma visible columns, 15 leaves) keeps UV_DC_PRED, eobs 0/0 and flat recon. `hbdChromaTarget420` gains optional patchW/patchH for the 8x8 residual patch, `readHbdChromaTile`'s traversal is generalized from a hardcoded 2x2 to the real sbCols x sbRows grid (required by the 192x128 3x2 leaf case). Fixture fix-forwards: the P3-8m 64x64 DC/artifact control is replaced by the P3-8p flat 128x128 DC control; the P3-8n 80x72 mixed test now expects leaf 0 to select UV_H_PRED angle 0 (the 64x64 leaf is searched); the P3-8m 16x16 angle fixture uses the alternating above-row base so +3 stays the zero-residual winner; the P3-8m 16x16 coded-residual fixture uses a mid-range chroma base so the +192 residual does not clamp on V.
- RED (`red_p3_8p_l6.log`, before the search): 9 cases, 2 passed / 7 failed, 463 assertions, 440 passed / 23 failed (the two flat DC controls passed on the old DC-only code). Old output on the target leaf 3: UV mode 0 instead of UV_V_PRED (1) / UV_H_PRED (2) / UV_PAETH_PRED (12) / UV_D45_PRED (3); eobs U/V 497/497 for the V and 12-bit copies, 528/528 for H and PAETH, 382/382 for the angle delta, 201/201 for the D45 top-right case, and UV_DC_PRED on the coded-residual case; V/H/12-bit target recon diffs 448/512/704 bytes.
- GREEN (`focus_p3_8mnp_l6.log`): P3-8m/P3-8n/P3-8p 25 cases / 2,392 assertions. Full l6 (`l6_after_p3_8p.log`): 660/660 cases, 1,508,864 assertions (was 652/652, 1,508,494). Other suites (`suites_after_p3_8p.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841; the hardcoded 10-bit artifact size check is now 2,831 bytes, so the byte-loop assertion count is 235 lower than P3-8o's 927,076).
- `probe_p3_8p.py` 32 cases plus 4 determinism re-checks, `cases=32 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8o CLI `av1_gpu_cli_p3_8o.exe`, new = P3-8p CLI `av1_gpu_cli_p3_8p.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=True on every row): the 13 changed streams are artifact128x128_C420p10 2,898 -> 2,831 B, target64V_C420p10 3,616 -> 3,464 B, target64H_C420p10 3,558 -> 3,463 B, target64PAETH_C420p10 3,897 -> 3,464 B (the target block of each is the angle-0 V/H/PAETH predictor of the reconstructed 64x64-leaf chroma edges, so the new search selects the non-DC UV mode there), grid104x72_C420p10 3,464 -> 3,444 B, grid72x104_C420p10 4,612 -> 4,396 B, grid104x104_C420p10 7,512 -> 7,263 B, grid128x128_C420p10 8,442 -> 8,240 B, grid192x128_C420p10 12,643 -> 12,309 B, grid64x128_C420p10 4,393 -> 4,310 B, grid128x128_C420p12 8,498 -> 8,453 B, grid104x72_C420p12 3,506 -> 3,506 B, grid192x128_C420p12 12,701 -> 12,551 B; luma SSE unchanged in every case. Controls byte-identical old vs new (19): 8-bit 128x128/88x72/72x88/72x72 C420; 8-bit 128x128 4:4:4/4:2:2/mono; HBD 128x128 4:4:4/4:2:2/mono; lossless 128x128 C420, 128x128 C420p10 and 64x64 C420p10; and the HBD 4:2:0 natural shapes 64x64, 72x72, 80x72, 88x72, 96x72 and 128x96 where the 64x64-leaf search still selects UV_DC_PRED (DC wins the RD on those grid sources). Determinism bytes: grid128x128_C420p10 8,240; grid104x104_C420p10 7,263; grid192x128_C420p12 12,551; grid104x72_C420p10 3,444. Named re-baseline (`regen_p3_8p_artifacts.py`, `regen_p3_8p_artifacts.log`): the old P3-8o CLI reproduces the committed pair byte-for-byte (`structural_keyframe_10bit_128.obu` 2,898 B sha D57C0BA453742B75D47B4DB1244239D985A72342BD07AB2068C53968937DFB15; `keyframe_10bit_128_recon.raw` 49,152 B sha F454D8818B32AF8B18578819D6C41985C08D7E2B822EDA5E6D435869A221595C); the new P3-8p CLI writes `structural_keyframe_10bit_128.obu` 2,831 B sha 23F029C1521F43071CD84672DE522A7EFE3C3DF6ECDC1A20902B5FC51ACCE515 and `keyframe_10bit_128_recon.raw` 49,152 B sha 39193726A512F6F2D031F09EF5C00AC09CE9BDF4681FBEFC24C81565968E084C, and both libdav1d and libaom-av1 decode the new OBU to exactly the new recon (49,152 B). `av1_cli_tests` 79/79 (the hardcoded artifact size check is now 2,831 B).
- Gates: Release CTest 25/25 in 315.80 s (`ctest_release_p3_8p.log`); Debug ASan CTest 25/25 in 2060.22 s (`ctest_asan_p3_8p.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8p.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8p.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8p.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8p.log`), matrix doc regenerated for the 2,831 B artifact and P4-10a note; proof part 3 936 cases / 596.1 s, part 4 1,392 cases / 886.3 s, 0 failures (`size3_run_p3_8p.log`, `size4_run_p3_8p.log`); 16 legacy probes 16/16 ALL_OK (`probes_after_p3_8p.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8p.log`).

Limits at P3-8p: independent chroma UV mode search runs on the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves and on the HBD 4:2:0 8x8/16x16/64x64 lossy leaves; 8-bit 4:4:4/4:2:2, HBD 4:4:4/4:2:2, monochrome, lossless and legacy stay UV_DC_PRED at P3-8p (the 8-bit 4:4:4 8x8 leaf is fixed forward by P3-8q); CFL is searched only on the 8-bit 4:2:0 8x8/16x16 leaves. The HBD chroma cost estimate keeps the frame-start default rate tables with zero skip/dc-sign contexts. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.

## Independent chroma UV mode search on the 8-bit 4:4:4 keyframe 8x8 lossy leaves (P3-8q) (2027-01-02)

P3-8i/P3-8j/P3-8k ported the reference independent chroma search to the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves, P3-8l added CFL on the 8x8/16x16 leaves, P3-8m/P3-8n/P3-8p did the HBD (10/12-bit) 4:2:0 16x16/8x8/64x64 leaves, and P3-8o clamped the 8-bit 16x16-leaf chroma reference counts to the frame edge. The 8-bit 4:4:4 8x8 lossy leaf still emitted UV_DC_PRED. P3-8q runs the same independent chroma search on that leaf: an 8x8 chroma block at luma coordinates (ss_x = ss_y = 0) with TX_8X8 and the luma 8x8 availability tables (plus the P3-8o frame-edge clamp), 61 candidates, the `variancePair8x8` fast loop and stable selection sort, the 16+DC full loop with `buildIntraPredictorsUv` 8x8 prediction, `getIntraUvTxType` tx type, 8x8 forward/quantize (`g.uscan8`)/inverse transforms, chroma SSE << 4, `txbEstimateCoeffBits`, `getIntraUvFastRate` at BLOCK_8X8 under the leaf's luma mode and the keyframe lambda. Named deviation: the pinned SVT reference hardcodes 4:2:0 subsampling in the intra chroma predictor and the independent-mode search (`enc_intra_prediction.c:442-443`, `product_coding_loop.c:7466-7734`), so this is the same algorithm mapped to AV1-spec 4:4:4 geometry, not a verbatim SVT 4:4:4 path. CFL remains unsearched on 4:4:4 (the leaf passes `lumaRecon = nullptr` and the CFL block is gated off). The 4-slot chroma output stride is fixed forward for the 4:4:4 16x16/8x8 leaves.

- `src/l6_pipeline/pipeline.cpp`: `chooseKeyframeChroma420<DB>` gains a trailing `bool chroma444 = false`. For 4:4:4 the 8x8 luma leaf's chroma block is 8x8 at luma coordinates (`uvX = px`, `uvY = py`), so the DB = 8 instantiation runs the shared independent chroma search: 61 candidates (13 UV modes; 7 angle deltas -3..+3 for UV_V_PRED..UV_D67_PRED), `variancePair8x8` fast loop over Cb/Cr with the reference stable selection sort, full loop over the 16 lowest candidates plus UV_DC_PRED when absent (17), `intra::buildIntraPredictorsUv` 8x8 from the reconstructed chroma edges and the above/left UV neighbour modes mapped through `uv2y`, `getIntraUvTxType(c.uv, TX_8X8, 1)` tx type, `fwdTxfm2d8x8` -> `quantizeFp8x8(cb, g.qt, g.uscan8, ...)` -> `invTxfm2dAdd8x8`, chroma SSE << 4, `txbEstimateCoeffBits` at TX_8X8, `getIntraUvFastRate` at BLOCK_8X8/bwidth 8/bheight 8 under the leaf's luma mode (a filter-intra winner maps to `fimodeToIntraMode[fi]`), RDCOST with the keyframe lambda and strict '<'. Availability: the luma 8x8 tables via `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` with lumaB = 8 and the P3-8o frame-edge clamp `nTR = haveTR ? min(DB, cw - (uvX + DB)) : 0`, `nBL = haveBL ? min(DB, ch - (uvY + DB)) : 0`. CFL is gated off on 4:4:4 (`lumaRecon != nullptr && !chroma444`; the leaf passes nullptr), and `getIntraUvFastRate`'s hardcoded 4:2:0 ss_x/ss_y feeds only its palette branch, which is disabled at this call site (enablePalette = 0). `encodeKeyframeGridLeaf8` runs the search when `!monochrome && g.chroma444 && g.txtTables != nullptr`, emits `writeUvMode(cfl_allowed = 1, luma mode, chosenUv)`, `writeUvAngleDelta(BLOCK_8X8, chosenUv, chosenAngle)` when `chroma444Chosen`, chroma `writeBlockCoeffs` at TX_8X8/BLOCK_8X8 with `g.uscan8`, `uv2y(uvMode)` as the intra direction and the UV-derived tx type, writes the recon from `predU`/`predV`, updates `uvModeAbove`/`uvModeLeft`, and returns before the 4:4:4 DC fallback (the fallback now covers only the no-txtTables case). Fix-forward (4:4:4 chroma output-slot stride): `encodeKeyframeGridLeaf16` and `encodeKeyframeGridLeaf8`'s 4:4:4 branches (and the leaf-8 fallback) wrote chroma coefficients at `idx*1024 + i`, which collided with the leaf-64 multi-TU layout `(idx*4 + tuIdx)*1024` on mixed 64x64+8x8/16x16 grids; they now write at `(std::size_t)idx*4096 + i` (four 1024-entry slots per leaf, matching the l20 API caller's existing 4x allocation).
- `src/l6_pipeline/pipeline.h`: the output-array contract now documents the per-leaf chroma stride: 4:2:0 one 1024-entry slot at `leaf*1024`, 4:4:4 four slots at `leaf*4096` (a 64x64 leaf writes its four TX_32X32 TUs at +0/+1024/+2048/+3072; 16x16/8x8 leaves use the low 256/64 of their slot), 4:2:2 two slots at `leaf*2048`; `eobsU/V[leaf]` holds the leaf's last chroma TU end-of-block and 8x8 lossless leaves write no coeffs (eobs 0xFFFF).
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`: 8 new P3-8q cases plus the `ChromaTarget444` oracle. `runWalk`/`readBack`/`ReadCtx` take a trailing `chroma444` flag and size `coeffsU/V` as `leafCount*1024*(chroma444 ? 4 : 1)`; `readBack` reads the 4:4:4 UV mode/angle delta after the luma mode and reads 4:4:4 chroma back in raster order (leaf 64: four TX_32X32 TUs per plane; leaf 16: TX_16X16 at `idx*4096`; leaf 8: TX_8X8 at `idx*4096`). `chromaTarget444` builds U/V images whose target 8x8 leaf chroma block is exactly the independent chroma predictor (uvMode, angle) of the reconstructed 4:4:4 edges: a base walk with `chroma444 = true` establishes the chroma edges and neighbour UV modes; the predictor uses the luma 8x8 availability tables with ss_x = ss_y = 0 and edge-clamped counts (nTR = min(8, cw - (uvX + 8)) when available, nBL likewise). Cases: (1) `UV_V_PRED for a vertical chroma copy`: 72x72 = one 64x64 leaf + seventeen 8x8 leaves, target leaf 17 at (64,64); custom steeper horizontal base gradient `u = (x*25 + y*7 + 29) & 0xff`, `v = 255 - u` (with the default smooth fixture the TX_8X8 all-zero coefficient estimate of 2,731/plane makes an angle+1 one-coefficient residual cheaper than the exact angle-0 copy: angle-0 cost 608,348 vs angle+1 583,250, so the steep fixture makes angle 0 the RD winner); asserts UV_V_PRED, angle 0, eobs 0/0, target top-left recon == target. (2) `UV_H_PRED for a horizontal chroma copy`: same grid, UV_H_PRED, angle 0, eobs 0/0. (3) `UV_PAETH_PRED for a PAETH chroma copy`: UV_PAETH_PRED, angle 0, eobs 0/0. (4) `selects a UV angle delta`: UV_V_PRED angle -3, eobs 0/0. (5) `coded chroma residual under a non-DC UV mode uses TX_8X8`: V_PRED target with a +48 top-left perturbation, asserts UV mode != UV_DC_PRED and eobs U/V > 0. (6) `flat 4:4:4 chroma keeps UV_DC_PRED on 8x8 keyframe leaves`: flat 128 chroma, target UV_DC_PRED angle 0, eobs 0/0, 8x8 recon diff 0. (7) `uses the top-right count on a non-rightmost leaf`: 88x72 4:4:4 leaf 21 at (64,64), above row from the 16x16 leaf at (64,48) gives nTR = 8; D45 at angle 0 needs all eight top-right pixels; asserts UV_D45_PRED, angle 0, eobs 0/0, 8x8 recon diff 0. (8) `uses the bottom-left count on a left-column leaf`: 72x72 4:4:4 leaf 3 at (64,16), left column from the 64x64 leaf at (0,0) gives nBL = 8; D203 reads the bottom-left pixels; asserts UV_D203_PRED, angle 0, eobs 0/0, 8x8 recon diff 0.
- RED 1 (`red_p3_8q_l6_final.log`, unmodified HEAD pipeline + final tests): 8 cases, 1 passed / 7 failed, 2,924 assertions, 2,320 passed / 604 failed. 582 of the failures are `bad == 0` coefficient-slot mismatches (80 in each of the six 72x72 target cases, 102 in the 88x72 D45 case): old leaf16/leaf8 4:4:4 stores wrote at `idx*1024`, colliding with the leaf-64 multi-TU layout `(idx*4 + tuIdx)*1024` while the harness reads the 4-slot stride `idx*4096`. This exposed the pre-existing 4:4:4 chroma output-slot collision; the store stride was fixed forward first (`(std::size_t)idx*4096 + i`, three sites: leaf16 4:4:4, leaf8 4:4:4, leaf8 fallback).
- RED 2 (`red_p3_8q_l6_final_behavior.log`, stride fix-forward only, search absent): 8 cases, 1 passed / 7 failed, 2,924 assertions, 2,902 passed / 22 failed. The flat DC control passed on the old DC-only 4:4:4 code; the seven non-DC/target cases failed because old leaf 8 emitted UV mode 0 (DC_PRED) on the target leaf: V target 0 vs UV_V_PRED (1), eobs U/V 29/29; H target 0 vs UV_H_PRED (2), eobs 3/3; PAETH target 0 vs UV_PAETH_PRED (12), eobs 8/8; angle -3: 0 vs UV_V_PRED (1), angle 0 vs -3, eobs 15/7; coded residual: UV mode 0 failed != UV_DC_PRED; D45 88x72: 0 vs UV_D45_PRED (3), eobs 40/40, recon diff 113; D203 72x72: 0 vs UV_D203_PRED (7), eobs 3/3, recon diff 97. The earlier `red_p3_8q_l6.log` recorded the same behavior RED (V eobs 7/7) with the default smooth V base before the final steep V fixture was adopted.
- GREEN (`green_p3_8q_l6.log`, P3-8q focus): 8 cases / 2,924 assertions. Full l6 (`green_p3_8q_l6_full.log`): 668/668 cases, 1,511,788 assertions (was 660/660, 1,508,864). Other suites (`suites_after_p3_8q.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8q.py` 30 cases plus 4 determinism re-checks, `cases=30 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8p CLI `av1_gpu_cli_p3_8p.exe`, new = P3-8q CLI `av1_gpu_cli_p3_8q.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=True on every row): the 10 changed streams are grid72x72_C444 7,319 -> 7,182 B, grid88x72_C444 8,643 -> 8,437 B, grid72x88_C444 8,663 -> 8,524 B, grid96x72_C444 9,818 -> 9,669 B, grid104x72_C444 11,958 -> 11,801 B, grid72x104_C444 12,702 -> 12,561 B, grid88x88_C444 10,248 -> 10,078 B, target8V_C444 3,658 -> 3,584 B, target8H_C444 3,658 -> 3,584 B, target8PAETH_C444 3,660 -> 3,584 B (the target 8x8 leaf of each target stream is the angle-0 V/H/PAETH predictor of the reconstructed 8x8-leaf chroma edges, so the new search selects the non-DC UV mode there); luma SSE unchanged in every case. Controls byte-identical old vs new (20): C444 128x128/64x64/64x128/128x64 and 104x104 (64x64 leaves only; not searched in this slice), C444 80x80 (64x64 + 16x16 leaves; 4:4:4 16x16 is not searched in this slice), C420 128x128/72x72/88x72/72x88, C422 128x128/72x72/88x72/72x88, Cmono 128x128, C444p10/C422p10/C420p10 128x128, and lossless 72x72 and 128x128 C444. Determinism bytes: grid72x72_C444 7,182; grid88x72_C444 8,437; grid72x88_C444 8,524; grid88x88_C444 10,078. No committed artifact changed.
- Gates: Release CTest 25/25 in 331.37 s (`ctest_release_p3_8q.log`); Debug ASan CTest 25/25 in 2064.46 s (`ctest_asan_p3_8q.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8q.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8q.txt` 920,796 B / 442 lines, sha `6156095278ECF3C52096343C5479975DBFE6D0E2C55EFC29B816894C8372BB9C`, diff 0; `gate_after_p3_8q.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8q.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8q.log`), matrix doc unchanged; proof part 3 936 cases / 582.4 s, part 4 1,392 cases / 855.9 s, 0 failures (`size3_run_p3_8q.log`, `size4_run_p3_8q.log`); 16 legacy probes 16/16 ALL_OK (`probes_after_p3_8q.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8q.log`).

Limits at P3-8q: independent chroma UV mode search now runs on the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves, on the 8-bit 4:4:4 keyframe 8x8 lossy leaves and on the HBD 4:2:0 8x8/16x16/64x64 lossy leaves; 8-bit 4:4:4 16x16/64x64, 8-bit 4:2:2, HBD 4:4:4/4:2:2, monochrome, lossless and legacy stay UV_DC_PRED; on 4:4:4 the CFL candidate is not searched (lumaRecon stays nullptr, the CFL block is gated off); CFL is searched only on the 8-bit 4:2:0 8x8/16x16 leaves. The 4:4:4 search is the 4:2:0 reference algorithm mapped to 4:4:4 geometry (ss_x = ss_y = 0, 8x8 chroma block at luma coordinates, luma 8x8 availability tables) because the pinned SVT reference hardcodes 4:2:0 subsampling in enc_intra_prediction.c:442-443 and product_coding_loop.c:7466-7734. The HBD chroma cost estimate keeps the frame-start default rate tables with zero skip/dc-sign contexts. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open. The HBD 4:4:4 8x8 leaf named here as UV_DC_PRED was fixed forward by P3-8r.

## Independent chroma UV mode search on the HBD (10/12-bit) 4:4:4 keyframe 8x8 lossy leaves (P3-8r) (2027-01-02)

P3-8m/P3-8n ported the independent chroma search to the HBD (10/12-bit) 4:2:0 keyframe 16x16 and 8x8 lossy leaves, P3-8p added the HBD 4:2:0 64x64 leaf, and P3-8q added the 8-bit 4:4:4 8x8 leaf. The HBD 4:4:4 8x8 leaf still emitted UV_DC_PRED: `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8` took its `if (chroma444)` branch without searching, and the existing HBD 8x8-chroma helper `chooseKeyframeChroma420Hb` assumed 4:2:0 chroma coordinates. P3-8r maps that helper to AV1-spec 4:4:4 geometry and wires it into the HBD leaf 8, the HBD analog of P3-8q.

- `src/l6_pipeline/pipeline.cpp`: `chooseKeyframeChroma420Hb` gains a trailing `bool chroma444 = false`. For 4:4:4 `uvX = px`, `uvY = py` (the 8x8 chroma block sits at luma coordinates); the top-right/bottom-left availability uses the luma 8x8 tables (`keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` with lumaB = 8) and keeps the P3-8o frame-edge clamp `nTR = haveTR ? min(8, cw - (uvX + 8)) : 0`, `nBL = haveBL ? min(8, ch - (uvY + 8)) : 0`; the chroma rate estimate uses `BLOCK_8X8`/8x8 rather than `BLOCK_16X16`/16x16. The search body is the existing HBD 8x8-chroma search: 61 candidates (13 UV modes; 7 angle deltas -3..+3 for UV_V_PRED..UV_D67_PRED), `analysis::temporal::highbd10Var8x8` fast loop over Cb/Cr with the reference stable selection sort, full loop over the 16 lowest candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsHigh` 8x8 from the reconstructed chroma edges and above/left UV neighbour modes mapped through `uv2y` (a filter-intra winner maps to `fimodeToIntraMode[fi]`), `getIntraUvTxType(c.uv, TX_8X8)` tx type, `quantizeFpHb` -> `invTxfm2dAddHb` (10-bit domain), chroma SSE << 4, `txbEstimateCoeffBits` at TX_8X8, `getIntraUvFastRate` at BLOCK_8X8 under the leaf's luma mode, RDCOST with the HBD keyframe lambda and strict '<'.
- Wiring and emission (`encodeFrameKeyframeGridHbd10Q`'s lossy `leaf8`): when `!monochrome && chroma444 && txtTables != nullptr` the leaf reads the above/left UV neighbour modes at luma mi coordinates (`uvmiColT = px / 4`, `uvmiRowT = py / 4`) and calls `chooseKeyframeChroma420Hb(..., &chroma444Choice, true)`. The UV symbol uses `chosenUv = chroma444Chosen ? chroma444Choice.uvMode : (chromaChosen ? chroma.uvMode : UV_DC_PRED)`, `writeUvMode(0, luma mode, chosenUv)` (`cfl_allowed = 0`; no HBD CFL), `writeUvAngleDelta(BLOCK_8X8, ...)` when `chromaChosen || chroma444Chosen`, and the new `if (chroma444)` branch first handles `chroma444Chosen`: it sets `uvModeAbove[uvmiCol]`/`uvModeLeft[uvmiRow]`, derives `uvDir = uv2y(chroma444Choice.uvMode)`, and for each plane writes chroma `writeBlockCoeffs` at TX_8X8/BLOCK_8X8 with `scan8`, the chosen tx type and `COMPONENT_CHROMA`, copies `crec[y*8+x]` into `crecon[(uvY+y)*cw+uvX+x]`, and returns. The original 8x8 DC_PRED/TX_8X8 DCT_DCT fallback remains for the no-txtTables case.
- Named deviation: the pinned SVT reference hardcodes 4:2:0 chroma subsampling in its intra chroma predictor (`enc_intra_prediction.c:442-443`) and independent-mode search (`product_coding_loop.c:7466-7734`), so this is the same algorithm mapped to AV1-spec 4:4:4 geometry (`ss_x = ss_y = 0`, 8x8 chroma block at luma coordinates, luma 8x8 availability tables), not a verbatim SVT 4:4:4 path. CFL is not searched on the HBD path (no HBD CFL kernels); the emitted UV mode row uses `cfl_allowed = 0`. The HBD chroma cost estimate keeps the frame-start default rate tables with zero skip/dc-sign contexts.
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp`: `runTxt` gains a trailing `int chroma444 = 0` (chroma W/H = W/H) and passes it to `encodeFrameKeyframeGridHbd10Q`; `readHbdChromaTile` (both overloads) gains a trailing `bool chroma444 = false` and reads 4:4:4 tiles back in raster order (leaf 64: four TX_32X32 TUs per plane at `uvmiRow + ty/4`, `uvmiCol + tx/4`; leaf 16: TX_16X16 at `uvmiRow`/`uvmiCol`; leaf 8: TX_8X8 with `uv2y(uvMode)`). New `HbdChromaTarget444` oracle: `hbdChromaTarget444` runs a base walk with `chroma444 = true` to establish the reconstructed chroma edges and above/left UV neighbour modes, then builds U/V images whose target 8x8 leaf chroma block is exactly the independent chroma predictor (uvMode, angle) of those edges with the luma 8x8 availability tables and the frame-edge clamp (`cornerDelta` perturbs the top-left patch to force a coded residual); `fillChroma444Hbd` builds the `V = maxv - U` fixture. 9 new P3-8r cases: (1) `selects UV_V_PRED for a vertical chroma copy`: 72x72 10-bit, target leaf 17 at (64,64), steeper base `u = (x*100 + y*28 + 116) & 1023`, asserts UV_V_PRED, angle 0, eobs 0/0, 8x8 recon diff 0; (2) H_PRED horizontal copy; (3) PAETH copy; (4) UV angle -3 on V_PRED; (5) coded residual under a non-DC mode (+192 corner delta, asserts mode != UV_DC_PRED and eobs U/V > 0); (6) flat 512 DC control (UV_DC_PRED, angle 0, eobs 0/0, recon diff 0); (7) 88x72 leaf 21 at (64,64) D45 with nTR = 8; (8) 72x72 leaf 3 at (64,16) D203 with nBL = 8; (9) 12-bit 72x72 leaf 17 V copy.
- RED (`red_p3_8r_l6.log`, unmodified HEAD pipeline + final tests): 9 cases, 1 passed / 8 failed, 1,214 assertions, 1,184 passed / 30 failed; the flat DC control passed on the old DC-only 4:4:4 code, and the eight non-DC/target cases failed because old HBD 4:4:4 leaf 8 emitted UV mode 0: V target 0 vs UV_V_PRED (1), eobs 29/29, recon diff 120; H 0 vs UV_H_PRED (2), eobs 3/3, diff 128; PAETH 0 vs UV_PAETH_PRED (12), eobs 8/8, diff 121; angle 0 vs 1 and 0 vs -3, eobs 15/15, diff 118; coded residual mode 0 failed != UV_DC_PRED; D45 88x72 0 vs UV_D45_PRED (3), eobs 35/35, diff 123; D203 72x72 0 vs UV_D203_PRED (7), eobs 10/10, diff 124; 12-bit V 0 vs 1, eobs 29/29, diff 128.
- GREEN (`green_p3_8r_l6.log`, P3-8r focus): 9 cases / 1,214 assertions. Full l6 (`green_p3_8r_l6_full.log`): 677/677 cases, 1,513,002 assertions (was 668/668, 1,511,788). Other suites (`suites_after_p3_8r.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8r.py` 40 cases plus 4 determinism re-checks, `cases=40 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8q CLI `av1_gpu_cli_p3_8q.exe`, new = P3-8r CLI `av1_gpu_cli_p3_8r.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=True on every row): the 13 changed streams are grid72x72_C444p10 7,386 -> 7,256 B, grid88x72_C444p10 8,722 -> 8,504 B, grid72x88_C444p10 8,727 -> 8,599 B, grid96x72_C444p10 9,921 -> 9,761 B, grid104x72_C444p10 12,065 -> 11,920 B, grid72x104_C444p10 12,829 -> 12,694 B, grid88x88_C444p10 10,328 -> 10,157 B, grid72x72_C444p12 7,485 -> 7,419 B, grid88x72_C444p12 8,799 -> 8,724 B, grid72x88_C444p12 8,840 -> 8,768 B, target8V_C444p10 3,700 -> 3,634 B, target8H_C444p10 3,701 -> 3,634 B, target8PAETH_C444p10 3,704 -> 3,634 B; luma SSE unchanged in every case. Controls byte-identical old vs new (27): HBD C444p10 192x128 (64x64 leaves only), 128x128, 64x64, 64x128, 128x64, 80x80, 104x104; C444p12 128x128; 8-bit C444 128x128, 72x72, 88x72, 72x88; C420 128x128, 72x72; C422 128x128; C420p10 128x128, 72x72, 88x72, 80x72; C422p10 128x128, 72x72; Cmono10 128x128; C420p12 128x128, 72x72; lossless 72x72 C444p10, 128x128 C444p10, 72x72 C444. Determinism bytes: grid72x72_C444p10 7,256; grid88x72_C444p10 8,504; grid72x72_C444p12 7,419; target8V_C444p10 3,634. No committed artifact changed.
- Gates: Release CTest 25/25 in 314.72 s (`ctest_release_p3_8r.log`); Debug ASan CTest 25/25 in 2098.74 s (`ctest_asan_p3_8r.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8r.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8r.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8r.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8r.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8r.log`), matrix doc unchanged; proof part 3 936 cases / 566.5 s, part 4 1,392 cases / 846.5 s, 0 failures (`size3_run_p3_8r.log`, `size4_run_p3_8r.log`); 16 legacy probes 16/16 ALL_OK (`probes_after_p3_8r.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8r.log`).

Limits at P3-8r: independent chroma UV mode search now runs on the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves, the 8-bit 4:4:4 keyframe 8x8 lossy leaves, the HBD 4:2:0 8x8/16x16/64x64 lossy leaves, and the HBD 4:4:4 keyframe 8x8 lossy leaves; the 8-bit 4:4:4 16x16/64x64, 8-bit 4:2:2, HBD 4:4:4 16x16/64x64, HBD 4:2:2, monochrome, lossless and legacy paths stay UV_DC_PRED. On 4:4:4 the CFL candidate is not searched (8-bit: `lumaRecon` stays nullptr and the CFL block is gated off; HBD: no HBD CFL kernels and the emitted UV mode row uses `cfl_allowed = 0`); CFL is searched only on the 8-bit 4:2:0 8x8/16x16 leaves. The 4:4:4 search on both chains is the 4:2:0 reference algorithm mapped to AV1-spec 4:4:4 geometry because the pinned SVT reference hardcodes 4:2:0 subsampling in `enc_intra_prediction.c:442-443` and `product_coding_loop.c:7466-7734`. The HBD chroma cost estimate keeps the frame-start default rate tables with zero skip/dc-sign contexts. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open. The 8-bit 4:4:4 16x16 leaf named here as UV_DC_PRED was fixed forward by P3-8s.

## Independent chroma UV mode search on the 8-bit 4:4:4 keyframe 16x16 lossy leaves (P3-8s) (2027-01-02)

P3-8q added the 8-bit 4:4:4 8x8 leaf and P3-8r the HBD 4:4:4 8x8 leaf. The 8-bit 4:4:4 16x16 leaf still emitted UV_DC_PRED: `encodeKeyframeGridLeaf16` ran its `if (g.chroma444)` branch without searching, and the shared template `chooseKeyframeChroma420<DB>` only knew DB = 4, 8 and 32. P3-8s adds DB = 16 / TX_16X16 and wires it into the 8-bit 4:4:4 16x16 lossy leaf.

- `src/l6_pipeline/pipeline.cpp`: new local `variancePair16x16` (two-buffer VAR(16,16) via `analysis::varianceCore(a, 16, b, 16, 16, 16, sse, &sum)`, same rounding as `variancePair8x8`). `chooseKeyframeChroma420<DB>` gains the DB = 16 fast-loop arm (`variancePair16x16` on Cb/Cr), `txSizeInt = TX_16X16`, and the DB = 16 full-loop transform `fwdTxfm2d16x16` -> `quantizeFp16x16(cb, g.qt, g.lscan16, qc[comp], dq[comp], &eob[comp])` -> `invTxfm2dAdd16x16`; `getIntraUvTxType(c.uv, TX_16X16, 1)` and `txbEstimateCoeffBits` at TX_16X16; the CFL block stays `if constexpr (DB == 4 || DB == 8)` so DB = 16 skips it. For DB = 16 the template takes the `else` availability arm: `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` with lumaB = 16 and the P3-8o frame-edge clamp `nTR = haveTR ? min(16, cw - (uvX + 16)) : 0`, `nBL = haveBL ? min(16, ch - (uvY + 16)) : 0`; `getIntraUvFastRate` is called at BLOCK_16X16/bwidth 16/bheight 16 under the leaf's luma mode (filter-intra winner mapped through `fimodeToIntraMode`), RDCOST with the keyframe lambda and strict '<'. The search body is shared: 61 candidates (13 UV modes; 7 angle deltas -3..+3 for the directional modes), reference stable selection sort, 16+DC full loop, `intra::buildIntraPredictorsUv` 16x16 from the reconstructed 4:4:4 edges and above/left UV neighbour modes mapped through `uv2y`, chroma SSE << 4.
- Wiring and emission (`encodeKeyframeGridLeaf16`): a new `if (!g.monochrome && g.chroma444 && g.txtTables != nullptr)` block computes `uvRow = (choice.filterIntra != FILTER_INTRA_MODES) ? fimodeToIntraMode[choice.filterIntra] : choice.mode` and calls `chooseKeyframeChroma420<16>(g, px, py, uvRow, 16, hasTop, hasLeft, nullptr, 0, true)` into `chroma444Choice`. The UV symbol uses `chosenUv = chromaChosen ? chroma.uvMode : (chroma444Chosen ? chroma444Choice.uvMode : UV_DC_PRED)` and `chosenAngle` likewise; it emits `writeUvMode(cflAllowed = 1, choice.mode, chosenUv)` and `writeUvAngleDelta(BLOCK_16X16, chosenUv, chosenAngle)` when `chromaChosen || chroma444Chosen` (`writeCflAlphas` stays on the 4:2:0 CFL path only). The `if (g.chroma444)` branch first handles `chroma444Chosen`: sets `uvModeAbove[uvmiCol+cc]`/`uvModeLeft[uvmiRow+rr]` for the 4x4 chroma mi, derives `uvDir = uv2y(chroma444Choice.uvMode)`, stores per-plane quantized coefficients at `(size_t)idx * 4096` and `eobs[idx]`, writes `writeBlockCoeffs(g.w, g.fc, cna, cqc, g.lscan16, TX_16X16, BLOCK_16X16, ceob, uvmiRow, uvmiCol, 1, uvDir, COMPONENT_CHROMA, (TxType)chroma444Choice.txType, g.qindex, 0, g.chromaMiCols, g.chromaMiRows)`, copies `crec[y*16+x]` into `crecon[(uvY+y)*cw+uvX+x]`, and returns before the DC fallback. The no-txtTables fallback remains a 16x16 DC_PRED block coded as one TX_16X16 DCT_DCT TU per plane.
- Named deviation: the pinned SVT reference hardcodes 4:2:0 chroma subsampling in its intra chroma predictor (`enc_intra_prediction.c:442-443`) and independent-mode search (`product_coding_loop.c:7466-7734`), so this is the same algorithm mapped to AV1-spec 4:4:4 geometry (`ss_x = ss_y = 0`, 16x16 chroma block at luma coordinates, luma 16x16 availability tables with the P3-8o clamp), not a verbatim SVT 4:4:4 path. CFL is not searched on 4:4:4 (`lumaRecon` stays nullptr and the CFL block is gated off). The flat-chroma-under-H_PRED expectation follows the reference UV rate term (`product_coding_loop.c:7710-7727`): the default `uv_mode_cdf` row for `cfl_allowed = 1` and luma H_PRED makes UV_H_PRED about 45% probable versus about 16% for UV_DC_PRED, so at zero residual the search selects UV_H_PRED angle 0 (measured 1,182 bits vs 1,348 for DC).
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp`: `chromaTarget444` generalized to `db = lumaB` (8 or 16; `log2 = 2` for 16; `kTr16 = {255,85,119,85,127,85,119,85}`, `kBl16 = {84,16,84,0,84,16,84,0}`; `above[2][32]`, `left[2][32]`, `pred[2][256]`); `readBack`'s 4:4:4 leaf-16 branch now reads TX_16X16 chroma with `uvDir` instead of `entropy::DC_PRED` and accumulates `chromaEnergy`. 10 new P3-8s cases: 80x80 leaf 9 at (64,64) unless noted: (1) V_PRED copy on the steep base `u = (x*25 + y*7 + 29) & 0xff`, `v = 255 - u`; (2) H_PRED copy; (3) PAETH copy; (4) angle -3 on V_PRED; (5) coded residual under a non-DC mode (4x4 +160 patch at the target top-left, asserts mode != UV_DC_PRED and eobs U/V > 0; a single +48 corner quantized to zero at qindex 100 in both planes and was raised to the 4x4 +160 patch); (6) flat chroma with cosine-bump luma (`cflLumaTile420(W,H,64,64,16)`, leaf 9 luma mode DC): UV_DC_PRED, angle 0, eobs 0/0, recon diff 0; (7) flat chroma under the default H_PRED luma: UV_H_PRED, angle 0, eobs 0/0, recon 128 diff 0; (8) D45 with full nTR = 16 on 96x80 leaf 5 at (64,32); (9) D203 with full nBL = 16 on the same leaf; (10) D45 with the partial nTR = 8 frame-edge clamp on 88x80 leaf 17 at (64,64).
- RED (`red_p3_8s_l6.log`, unmodified HEAD pipeline + final tests): 10 cases, 1 passed / 9 failed, 2,296 assertions, 2,267 passed / 29 failed; the cosine-bump-luma flat DC control passed on the old DC-only 4:4:4 code, and the nine failing cases failed because old 8-bit 4:4:4 leaf 16 emitted UV mode 0: V target 0 vs UV_V_PRED (1), eobs 121/121, recon diff 256; H 0 vs UV_H_PRED (2), eobs 21/21, diff 16; PAETH 0 vs UV_PAETH_PRED (12), eobs 122/122; angle 0 vs 1 and 0 vs -3, eobs 153/153; coded residual mode 0 failed != UV_DC_PRED; flat-under-H_PRED 0 vs 2; D45 96x80 0 vs UV_D45_PRED (3), eobs 100/100, diff 454; D203 96x80 0 vs UV_D203_PRED (7), eobs 34/34, diff 378; D45 88x80 0 vs 3, eobs 225/225, diff 458.
- GREEN (`green_p3_8s_l6.log`, P3-8s focus): 10 cases / 2,296 assertions. Full l6 (`green_p3_8s_l6_full.log`): 687/687 cases, 1,515,298 assertions (was 677/677, 1,513,002). Other suites (`suites_after_p3_8s.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8s.py` 58 cases plus 4 determinism re-checks, `cases=58 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8r CLI `av1_gpu_cli_p3_8r.exe`, new = P3-8s CLI `av1_gpu_cli_p3_8s.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=True on every row): the 15 changed streams are grid80x80_C444 9,160 -> 8,932 B, grid96x80_C444 10,852 -> 10,436 B, grid72x80_C444 8,123 -> 7,969 B, grid88x80_C444 9,671 -> 9,359 B, grid80x96_C444 10,815 -> 10,461 B, grid96x96_C444 12,613 -> 12,059 B, grid128x96_C444 17,543 -> 17,004 B, grid88x72_C444 8,437 -> 8,319 B, grid72x88_C444 8,524 -> 8,379 B, grid96x72_C444 9,669 -> 9,442 B, grid88x88_C444 10,078 -> 9,774 B, grid104x88_C444 13,501 -> 13,275 B, target16V_C444 6,132 -> 5,970 B, target16H_C444 4,349 -> 4,248 B, target16PAETH_C444 4,387 -> 4,248 B; luma SSE unchanged in every case. Controls byte-identical old vs new (43): 8-bit C444 128x128, 64x64, 64x128, 128x64, 72x72, 104x72, 72x104, 104x104, 192x128 (no 16x16 leaves); 8-bit C420 128x128, 72x72, 88x72, 72x88; 8-bit C422 128x128, 72x72, 88x72, 72x88; Cmono 128x128; C444p10 128x128, 80x80, 96x80, 128x96, 72x72; C444p12 128x128, 80x80, 72x72; C420p10 128x128, 80x80, 72x72, 88x72; C422p10 128x128, 72x72; Cmono10 128x128; C420p12 128x128, 80x80, 72x72; lossless 72x72 C444, 80x80 C444, 128x128 C444, 80x80 C444p10; HBD 4:4:4 8x8 targets target8V/H/PAETH_C444p10. Determinism bytes: grid80x80_C444 8,932; grid96x80_C444 10,436; grid128x96_C444 17,004; target16V_C444 5,970. No committed artifact changed.
- Gates: Release CTest 25/25 in 320.63 s (`ctest_release_p3_8s.log`); Debug ASan CTest 25/25 in 2117.63 s (`ctest_asan_p3_8s.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8s.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8s.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8s.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8s.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8s.log`), matrix doc unchanged; proof part 3 936 cases / 588.3 s, part 4 1,392 cases / 883.9 s, 0 failures (`size3_run_p3_8s.log`, `size4_run_p3_8s.log`); 16 legacy probes 16/16 ALL_OK (`probes_after_p3_8s.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8s.log`).

Limits at P3-8s: independent chroma UV mode search now runs on the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves, the 8-bit 4:4:4 keyframe 8x8/16x16 lossy leaves, the HBD 4:2:0 8x8/16x16/64x64 lossy leaves, and the HBD 4:4:4 keyframe 8x8 lossy leaves; the 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4 16x16/64x64, HBD 4:2:2, monochrome, lossless and legacy paths stay UV_DC_PRED. On 4:4:4 the CFL candidate is not searched (8-bit: `lumaRecon` stays nullptr and the CFL block is gated off; HBD: no HBD CFL kernels and the emitted UV mode row uses `cfl_allowed = 0`); CFL is searched only on the 8-bit 4:2:0 8x8/16x16 leaves. The 4:4:4 search on both chains is the 4:2:0 reference algorithm mapped to AV1-spec 4:4:4 geometry because the pinned SVT reference hardcodes 4:2:0 subsampling in `enc_intra_prediction.c:442-443` and `product_coding_loop.c:7466-7734`. The HBD chroma cost estimate keeps the frame-start default rate tables with zero skip/dc-sign contexts. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open. The HBD 4:4:4 16x16 leaf named here as UV_DC_PRED was fixed forward by P3-8t.

## Independent chroma UV mode search on the HBD (10/12-bit) 4:4:4 keyframe 16x16 lossy leaves (P3-8t) (2027-01-02)

P3-8r added the HBD 4:4:4 8x8 leaf and P3-8s the 8-bit 4:4:4 16x16 leaf. The HBD 4:4:4 16x16 leaf still emitted UV_DC_PRED: `encodeFrameKeyframeGridHbd10Q`'s lossy `leaf16` emitted one TX_16X16 DCT_DCT DC block per plane, and the HBD helper `chooseKeyframeChroma420Hb` was an untemplated 8x8-chroma function. P3-8t templates that helper on the chroma block size (DB = 16 / TX_16X16) and wires it into the HBD 4:4:4 16x16 lossy leaf.

- `src/l6_pipeline/pipeline.cpp` (+131 / -57 lines): `KeyframeChromaChoiceHb` arrays enlarged to [256] (qcU/dqU/qcV/dqV int32, predU/predV uint16). `chooseKeyframeChroma420Hb` is now `template <int DB>`: `constexpr int kN = DB * DB`; `lumaB = chroma444 ? DB : 16`; `nTop = DB`; the P3-8o clamp `nTR = haveTR ? min(DB, cw - (uvX + DB)) : 0`, `nBL = haveBL ? min(DB, ch - (uvY + DB)) : 0`; `above/left[2][32]`, `srcBuf[2][256]`; the `predict` lambda runs `intra::buildIntraPredictorsHigh` at DB; the fast loop takes `if constexpr (DB == 8)` `highbd10Var8x8(pred[0], 8, srcBuf[0], 8, &sse)` + plane 1 else `highbd10Var16x16(pred[0], 16, srcBuf[0], 16, &sse)` + plane 1 (analysis::temporal, temporal_filter.cpp:1069); `txSizeInt = (DB == 8) ? TX_8X8 : TX_16X16` with `kTxSize`; the full loop uses `pred[2][256]`, `qc/dq[2][256]`, `rec[2][256]`, `res[kN]`, `cb[kN]`, `blk[kN]`, `highbdFwdTxfmHb(res, cb, DB, tp)` -> `quantizeFpHb(cb, qt, scan, kN, 0, qc[comp], dq[comp], &eob[comp])` -> `invTxfm2dAddHb(dq[comp], blk, DB, kTxSize, tt, bd)`; the UV rate row is `uvRateBs = (DB == 16 || !chroma444) ? BLOCK_16X16 : BLOCK_8X8`, `uvRatePx = (DB == 16 || !chroma444) ? 16 : 8`. The shared body is unchanged: 61 candidates (13 UV modes; 7 angle deltas -3..+3 for the directional modes), reference stable selection sort, 16 lowest candidates plus UV_DC_PRED when absent, `intra::buildIntraPredictorsHigh` from the reconstructed 4:4:4 chroma edges and above/left UV neighbour modes mapped through `uv2y`, `getIntraUvTxType(c.uv, txSizeInt, 1)`, chroma SSE << 4, `txbEstimateCoeffBits` at the chosen tx size, `getIntraUvFastRate` at the rate row under the leaf luma mode (a filter-intra winner maps through `fimodeToIntraMode[fi]`), RDCOST with the keyframe lambda and strict '<'.
- Wiring and emission (`encodeFrameKeyframeGridHbd10Q` `leaf16`): adds `KeyframeChromaChoiceHb chroma444Choice; bool chroma444Chosen = false;`. When `!monochrome && chroma444 && txtTables != nullptr`: `uvmiColT = px / 4`, `uvmiRowT = py / 4`; `aboveUv/leftUv` from `uvModeAbove`/`uvModeLeft` at those indices (gated by the luma `hasTop`/`hasLeft`); `uvRow = (choice.filterIntra != FILTER_INTRA_MODES) ? fimodeToIntraMode[choice.filterIntra] : choice.mode`; `chooseKeyframeChroma420Hb<16>(txtTables->me, txtLambda, qt, scan16, srcU, srcV, reconU, reconV, cw, ch, width, height, px, py, uvRow, bd, aboveUv, leftUv, &chroma444Choice, true)`; `chroma444Chosen = true`. The UV symbol uses `chosenUv = chromaChosen ? chroma.uvMode : (chroma444Chosen ? chroma444Choice.uvMode : UV_DC_PRED)` and `chosenAngle` likewise, emits `writeUvMode(cflAllowed = 1, choice.mode, chosenUv)` and `writeUvAngleDelta(BLOCK_16X16, chosenUv, chosenAngle)` when `chromaChosen || chroma444Chosen`. The `if (chroma444)` branch first handles `chroma444Chosen`: sets `uvModeAbove[uvmiCol+cc]` / `uvModeLeft[uvmiRow+rr]` over the 4x4 chroma mi, derives `uvDir = uv2y(chroma444Choice.uvMode)`, and per plane calls `writeBlockCoeffs(writer, fc, cna, cqc, scan16, TX_16X16, BLOCK_16X16, ceob, uvmiRow, uvmiCol, 1, uvDir, COMPONENT_CHROMA, (TxType)chroma444Choice.txType, qindex, 0, chromaMiCols, chromaMiRows)` with `cqc = qcU/qcV`, `crec = predU/predV`, `ceob = eobU/eobV`, copies `crec[y*16+x]` into `crecon[(uvY+y)*cw+uvX+x]`, and returns. The original 16x16 DC_PRED / TX_16X16 DCT_DCT fallback remains for the no-txtTables case. Existing `chooseKeyframeChroma420Hb` call sites pass `<8>` (HBD 4:2:0 leaf16, HBD 4:4:4 leaf8); DB = 8 behavior is unchanged.
- Named deviation: the pinned SVT reference hardcodes 4:2:0 chroma subsampling in its intra chroma predictor (`enc_intra_prediction.c:442-443`) and in the independent UV mode search (`product_coding_loop.c:7466-7734`), so this is the same algorithm mapped to AV1-spec 4:4:4 geometry (`ss_x = ss_y = 0`, 16x16 chroma block at luma coordinates, luma 16x16 availability tables with the P3-8o clamp), not a verbatim SVT 4:4:4 code path. CFL is not searched on the HBD path (no HBD CFL kernels; `UV_CFL_PRED` is never a candidate and no CFL alpha is coded); the emitted UV row uses `cfl_allowed = 1` for a 16x16 block (`rd_cost.c:483`).
- Flat-chroma luma-conditioned UV rate, measured while validating the fixtures: at 80x80 leaf 9 (64,64) with the default `hbdDefaultY` luma the leaf's luma mode is `V_PRED`; flat 512 chroma has zero residual under every candidate, so the reference UV rate term decides: `UV_V_PRED` angle 0 rate 1,132 bits vs `UV_DC_PRED` 1,459 bits vs `UV_H_PRED` angle 0 4,117 bits, all with cb = cr = 3,243 and sse = 0, matching `product_coding_loop.c:7710-7727` and the default `uv_mode_cdf[1][V_PRED]` row. The DC flat fixture therefore uses a cosine-bump HBD luma tile (`hbdLumaTileBump`) whose target luma mode is `DC_PRED`; both cases are asserted by separate tests.
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+408 / -14 lines): `hbdChromaTarget444` generalized to `db = lumaB` (8 or 16; `REQUIRE((lumaB == 8 || lumaB == 16))`; `log2 = (db == 16) ? 2 : 1`; `kTr16 = {255,85,119,85,127,85,119,85}`, `kBl16 = {84,16,84,0,84,16,84,0}`; `above/left[2][32]`, `pred[2][256]`); new helper `hbdLumaTileBump(W, H, bd, px, py, B)` (starts from `hbdDefaultY`, writes the cosine bump `512 + 240*cos(pi*(c+0.5)/B)*cos(pi*(r+0.5)/B)` inside the target leaf as `lround(v) << (bd - 10)`). 11 new P3-8t cases: (1) 80x80 leaf 9 at (64,64) 10-bit V_PRED copy on the steep base `u = (x*100 + y*28 + 116) & 1023`, `v = maxv - u`; (2) H_PRED copy on the default HBD chroma base; (3) PAETH copy; (4) UV angle -3 on V_PRED; (5) coded residual under a non-DC mode (4x4 patch of +640 at the target top-left, asserts mode != UV_DC_PRED and eobs U/V > 0); (6) flat chroma with the cosine-bump luma (leaf 9 luma mode DC_PRED): UV_DC_PRED, angle 0, eobs 0/0, 16x16 recon 512 diff 0; (7) flat chroma under the default V_PRED luma: yModes[target] == V_PRED (1), UV_V_PRED (1), angle 0, eobs 0/0, recon 512 diff 0; (8) D45 with full nTR = 16 on 96x80 leaf 5 at (64,32); (9) D203 with full nBL = 16 on 96x80 leaf 5; (10) D45 with the partial nTR = 8 frame-edge clamp on 88x80 leaf 17 at (64,64); (11) 12-bit V_PRED copy on the 80x80 leaf 9 steep-base fixture.
- RED (`red_p3_8t_l6.log`, unmodified P3-8s pipeline + final 11-test file): 11 cases, 1 passed / 10 failed, 940 assertions, 905 passed / 35 failed. The 1 pass is the DC-luma flat DC control (the old DC-only HBD 4:4:4 leaf-16 code emits UV_DC_PRED there). The ten failures on the old code (UV mode 0 emitted): V 0 vs UV_V_PRED (1), eobs 121/121, diff 464; H 0 vs UV_H_PRED (2), eobs 21/21, diff 256; PAETH 0 vs UV_PAETH_PRED (12), eobs 122/122, diff 488; angle 0 vs 1, uvAngles 0 vs -3, eobs 153/153, diff 485; coded residual mode 0 != UV_DC_PRED; flat under V_PRED luma 0 vs 1; D45 96x80 0 vs UV_D45_PRED (3), eobs 100/100, diff 487; D203 96x80 0 vs UV_D203_PRED (7), eobs 34/34, diff 466; D45 88x80 clamp 0 vs 3, eobs 225/239, diff 501; 12-bit V 0 vs 1, eobs 121/121, diff 496.
- GREEN (`green_p3_8t_l6.log`, P3-8t focus): 11 cases / 940 assertions. Full l6 (`green_p3_8t_l6_full.log`): 698/698 cases, 1,516,238 assertions (was 687/687, 1,515,298). Other suites (`suites_after_p3_8t.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8t.py` 101 cases plus 6 determinism re-checks, `cases=101 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8s CLI `av1_gpu_cli_p3_8s.exe`, new = P3-8t CLI `av1_gpu_cli_p3_8t.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True on every row): the 30 changed streams are grid80x80_C444p10 9,246 -> 9,017 B, grid96x80_C444p10 10,960 -> 10,558 B, grid72x80_C444p10 8,201 -> 8,049 B, grid88x80_C444p10 9,756 -> 9,476 B, grid80x96_C444p10 10,904 -> 10,539 B, grid96x96_C444p10 12,713 -> 12,163 B, grid128x96_C444p10 17,685 -> 17,140 B, grid88x72_C444p10 8,504 -> 8,423 B, grid72x88_C444p10 8,599 -> 8,441 B, grid96x72_C444p10 9,761 -> 9,554 B, grid88x88_C444p10 10,157 -> 9,869 B, grid104x88_C444p10 13,606 -> 13,374 B, grid80x80_C444p12 9,322 -> 9,213 B, grid96x80_C444p12 11,030 -> 10,838 B, grid72x80_C444p12 8,344 -> 8,297 B, grid88x80_C444p12 9,937 -> 9,753 B, grid80x96_C444p12 10,992 -> 10,847 B, grid96x96_C444p12 12,809 -> 12,572 B, grid128x96_C444p12 17,821 -> 17,661 B, grid88x72_C444p12 8,724 -> 8,584 B, grid72x88_C444p12 8,768 -> 8,725 B, grid96x72_C444p12 9,897 -> 9,742 B, grid88x88_C444p12 10,377 -> 10,200 B, grid104x88_C444p12 13,755 -> 13,716 B, target16V_C444p10 6,181 -> 6,019 B, target16H_C444p10 4,400 -> 4,295 B, target16PAETH_C444p10 4,438 -> 4,295 B, target16V_C444p12 6,207 -> 6,121 B, target16H_C444p12 4,422 -> 4,364 B, target16PAETH_C444p12 4,464 -> 4,364 B; luma SSE unchanged in every case (only chroma recon changed); 71 controls byte-identical (all 8-bit streams, including the P3-8s 4:4:4 grids with 16x16 leaves and the P3-8s target16 V/H/PAETH controls; 8-bit lossless 72x72/80x80/128x128 C444; HBD 4:4:4 grids without 16x16 leaves for C444p10 and C444p12 each; HBD C420p10/C422p10/Cmono10/C420p12/C422p12; HBD lossless 80x80 C444p10/C444p12; P3-8r HBD 8x8 targets target8V/H/PAETH_C444p10). Determinism bytes: grid80x80_C444p10 9,017; grid96x80_C444p10 10,558; grid128x96_C444p10 17,140; grid80x80_C444p12 9,213; target16V_C444p10 6,019; target16V_C444p12 6,121. No committed artifact changed.
- Gates: Release CTest 25/25 in 323.73 s (`ctest_release_p3_8t.log`); Debug ASan CTest 25/25 in 2106.23 s (`ctest_asan_p3_8t.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8t.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8t.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8t.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8t.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8t.log`; doc unchanged); proof part 3 936 cases / 578.1 s (`size3_run_p3_8t.log`; per-run logs `size3_*_p3_8t.log`), part 4 1,392 cases / 861.8 s (`size4_run_p3_8t.log`; per-run logs `size4_*_p3_8t.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8t.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8t.log`).

Limits at P3-8t: independent chroma UV mode search now runs on the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 lossy leaves, the 8-bit 4:4:4 keyframe 8x8/16x16 lossy leaves, the HBD 4:2:0 8x8/16x16/64x64 lossy leaves, and the HBD 4:4:4 keyframe 8x8/16x16 lossy leaves; the 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4 64x64, HBD 4:2:2, monochrome, lossless and legacy paths stay UV_DC_PRED. On 4:4:4 the CFL candidate is not searched, and the HBD path has no CFL candidate at all (no HBD CFL kernels; the HBD chroma cost estimate keeps the frame-start default rate tables with zero skip/dc-sign contexts). Flat 4:4:4 chroma under directional luma selects the luma-conditioned cheapest UV mode (HBD leaf 9: luma V_PRED, UV_V_PRED angle 0 1,132 bits vs UV_DC_PRED 1,459 bits and UV_H_PRED 4,117 bits, product_coding_loop.c:7710-7727); a DC-luma flat fixture picks UV_DC_PRED. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open. The CFL candidate on the 8-bit 4:4:4 8x8/16x16 leaves named here as not searched was fixed forward by P3-8u; the HBD path still has no CFL candidate. The HBD 4:2:0 8x8/16x16 CFL candidate named here as not searched was fixed forward by P3-8v (the HBD path now has reference HBD 4:2:0 CFL on those leaves; the HBD 4:4:4/4:2:2 path still has no CFL candidate, and the mapped HBD 4:4:4 AC extension stays open).

## CFL chroma search on the 8-bit 4:4:4 keyframe 8x8 and 16x16 lossy leaves (P3-8u) (2027-01-02)

P3-8l added the CFL candidate to the 8-bit 4:2:0 keyframe 8x8/16x16 leaves, P3-8q/P3-8s added the independent UV mode search on the 4:4:4 8x8/16x16 leaves, and P3-8t added that independent search on the HBD 4:4:4 16x16 leaf. On the 8-bit 4:4:4 8x8/16x16 leaves CFL was still not searched: `chooseKeyframeChroma420` gated the candidate on `if constexpr (DB == 4 || DB == 8)` and `!chroma444`, and the 4:4:4 call sites passed `lumaRecon = nullptr`. P3-8u enables the same CFL candidate on those leaves (cfl_allowed = 1: luma bwidth/bheight <= 32, `rd_cost.c:483`), with a mapped full-resolution 4:4:4 AC input and the leaf's transform size (TX_8X8 / TX_16X16). The 64x64 4:4:4 leaf stays DC/independent only (cfl_allowed 0).

- `src/l6_pipeline/md_cfl.h` (+7) / `src/l6_pipeline/md_cfl.cpp` (+17 / -1): new `mdc::cflLuma444Lbd(const std::uint8_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)` maps the reference 4:2:0 luma subsampling (`svt_cfl_luma_subsampling_420_lbd_c`, intra_prediction.c:421-431) to 4:4:4 geometry: no subsampling, every luma reconstruction sample enters the AC buffer at Q3 (`output_q3[i] = input[i] << 3`, rows at `kCflBufLine` stride, `input += input_stride`). `cflLumaSubsampling420Lbd`, `subtractAverage`, `cflPredictLbd`, the CflPlane evaluation and the CDF/alpha helpers are unchanged; `md_cfl.cpp` also gains the missing final newline. `src/l6_pipeline/pipeline.cpp` (+39 / -17): the CFL candidate block of `chooseKeyframeChroma420<DB>` is now `if constexpr (DB == 4 || DB == 8 || DB == 16)` and gates on `if (lumaRecon != nullptr)` (the `!chroma444` restriction is removed). AC select: `if (chroma444) mdc::cflLuma444Lbd(lumaRecon, lumaStride, acQ3, DB, DB); else mdc::cflLumaSubsampling420Lbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB);`; `const int log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4);`; `mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db);`. `evalCflPlane`'s transform chain gains the DB = 16 arm: `if constexpr (DB == 4)` 4x4 (`fwdTxfm2d4x4` / `quantizeFp4x4(cb, g.qt, g.lscan4, ...)` / `invTxfm2dAdd4x4`), `else if constexpr (DB == 8)` 8x8 (`fwdTxfm2d8x8` / `quantizeFp8x8(cb, g.qt, g.uscan8, ...)` / `invTxfm2dAdd8x8`), `else` 16x16 (`fwdTxfm2d16x16(res, cb, 16, tt)` / `quantizeFp16x16(cb, g.qt, g.lscan16, ev->qc, ev->dq, &ev->eob)` / `invTxfm2dAdd16x16(ev->dq, blk, 16, tt)`), all DCT_DCT. The CFL alpha search (reference `av1_cost_calc_cfl` / `md_cfl_rd_pick_alpha`), `cflPredictLbd` prediction, `checkBestIndependentCfl` selection (the independent winner keeps the leaf only when strictly cheaper; ties select CFL) and the alpha CDFs are the landed P3-8l machinery. `encodeKeyframeGridLeaf16`'s 4:4:4 call is now `chooseKeyframeChroma420<16>(g, px, py, uvRow, 16, hasTop, hasLeft, lumaRec, 16, true)` and `encodeKeyframeGridLeaf8`'s is `chooseKeyframeChroma420<8>(g, px, py, uvRow, 8, hasTop, hasLeft, lumaRec, 8, true)`. 4:4:4 emission: `encodeKeyframeGridLeaf16` now writes the CFL alphas as `entropy::writeCflAlphas(g.w, g.fc, chromaChosen ? chroma.cflAlphaIdx : chroma444Choice.cflAlphaIdx, chromaChosen ? chroma.cflAlphaSigns : chroma444Choice.cflAlphaSigns)` when `chosenUv == UV_CFL_PRED`; `encodeKeyframeGridLeaf8` writes them when `chosenUv == UV_CFL_PRED && (chromaChosen || chroma444Chosen)` from `chroma` if `chromaChosen` else `chroma444Choice`. The UV mode symbol already uses `cfl_allowed = 1` for the 8x8/16x16 4:4:4 leaves, the coefficient direction is `uv2y(UV_CFL_PRED) = DC_PRED` (intra.cpp:20-25) with the chosen DCT_DCT tx type, and the chroma reconstruction is the search's reconstructed CFL prediction. The 64x64 4:4:4 leaf still emits `cfl_allowed = 0` and never reaches the CFL block (DB = 32).
- Named deviation: the pinned SVT reference hardcodes 4:2:0 chroma in its CFL AC derivation (`svt_cfl_luma_subsampling_420_lbd_c`, intra_prediction.c:421-431) and its CFL search (product_coding_loop.c:7466-7734, enc_intra_prediction.c:442-443), so the 4:4:4 CFL AC is a mapped extension: full-resolution luma reconstruction at Q3 with the same average subtraction (`(DB*DB)>>1`, `2*log2db`), not a verbatim SVT 4:4:4 code path; CFL remains unsearched on the HBD path (no HBD CFL kernels; the HBD UV row keeps `cfl_allowed = 1` as a symbol-only allowance).
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+264 / -4): new `CflTarget444` struct and `cflTarget444(W, H, px, py, alphaU, alphaV, yOverride, cornerDelta, patchW, patchH, expectB)` inside the anonymous namespace (before `}  // namespace`): the 4:4:4 target chroma region is the flat-128 base (DC predictor 128) plus `clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6))`, where `ac = (lumaRecon << 3)` minus the block average with `round_offset (DB*DB)>>1`, `num_pel_log2 2*log2(DB)`, `DB = lumaB` (8/16/64). Six new P3-8u cases at the end of the file: (1) 16x16 CFL searched alphas on 80x80 leaf 9 (`cflLumaTile420(W,H,64,64,16)`, alpha U +4 / V -3: `t.signs == 6`, `t.idx == 0x32`, decoded `uvModes[9] == UV_CFL_PRED`, `uvAngles[9] == 0`, `cflSigns[9] == 6`, `cflIdx[9] == 0x32`, eobs U/V 0, 16x16 recon U/V diff 0); (2) 16x16 zero-sign U plane (alpha U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, recon U all 128 and V diff 0); (3) 8x8 CFL on 72x72 leaf 17 with alpha U +3 / V +2 (`signs == 7`, `idx == 0x21`, eobs 0/0, recon diff 0); (4) 16x16 coded residual under CFL (`cornerDelta 40` on the top-left 8x8 patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[9] > 0`, `eobsV[9] > 0`; DCT_DCT); (5) flat 4:4:4 chroma with the cosine-bump luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) 4:4:4 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`). `readBack`'s 4:4:4 64 branch now accumulates `chromaEnergy` from `lastEob` (the never-CFL fixture runs `readBack` with `requireChromaEnergy = true`); two stale preambles (P3-8q and P3-8s saying CFL is not searched on 4:4:4) are updated.
- RED (`red_p3_8u_l6.log`, unmodified P3-8t pipeline + final 6-test file): 6 cases, 1 passed / 5 failed, 743 assertions, 722 passed / 21 failed. The 1 pass is the flat-chroma control (the old DC-only 4:4:4 leaves already emit UV_DC_PRED there). Failures on the old code (4:4:4 leaves emitted UV mode 0 and no CFL alphas): 16x16 CFL `uvModes[9]` 0 vs 13, cflSigns -1 vs 6, cflIdx -1 vs 0x32, eobs U/V 5/5 vs 0/0, recon diff 114; zero-sign U 0 vs 13, -1 vs 1, -1 vs 3, eobsV 5 vs 0, diff 54; 8x8 CFL 0 vs 13, -1 vs 7, -1 vs 0x21, eobs 5/5 vs 0/0, diff 64; coded residual mode 0 vs 13, cflSigns -1, cflIdx -1; 64x64 never-CFL failed only `c.chromaEnergy > 0` (0 > 0) before the read-back energy fix.
- GREEN (`green_p3_8u_l6.log`, P3-8u focus): 6 cases / 743 assertions. Full l6 (`green_p3_8u_l6_full.log`): 704/704 cases, 1,516,981 assertions (was 698/698, 1,516,238); the existing P3-8q/P3-8s independent-search tests still pass (CFL did not steal those winners). Other suites (`suites_after_p3_8u.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8u.py` 71 cases plus 8 determinism re-checks, `cases=71 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8t CLI `av1_gpu_cli_p3_8t.exe`, new = P3-8u CLI `av1_gpu_cli_p3_8u.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True on every row): 16 changed 8-bit 4:4:4 streams: grid80x80_C444 8,932 -> 8,930 B, grid96x80_C444 10,436 -> 10,439 B, grid72x80_C444 7,969 -> 7,976 B, grid88x80_C444 9,359 -> 9,359 B (same size, different bytes), grid80x96_C444 10,461 -> 10,459 B, grid96x96_C444 12,059 -> 12,060 B, grid88x72_C444 8,319 -> 8,320 B, grid72x88_C444 8,379 -> 8,385 B, grid96x72_C444 9,442 -> 9,440 B, grid88x88_C444 9,774 -> 9,773 B, grid104x88_C444 13,275 -> 13,274 B, grid72x72_C444 7,182 -> 7,183 B, grid104x72_C444 11,801 -> 11,800 B, grid72x104_C444 12,561 -> 12,565 B, target16H_C444 4,250 -> 4,248 B and target16PAETH_C444 4,255 -> 4,248 B; luma SSE unchanged in every case (only chroma recon changed); 55 controls byte-identical (target16V_C444 and 7 C444 grids where CFL does not win or is not allowed: ctrl_grid128x128_C444, ctrl_grid64x64_C444, ctrl_grid64x128_C444, ctrl_grid128x64_C444, ctrl_grid192x128_C444, ctrl_grid104x104_C444, ctrl_grid128x96_C444; all 8-bit 4:2:0/4:2:2/monochrome grids; all HBD C444p10/C444p12 grids in the control set; HBD C420p10/C422p10/Cmono10/C420p12/C422p12 grids; 8-bit and HBD lossless; P3-8r HBD 8x8 targets ctrl_target8V/H/PAETH_C444p10). Determinism bytes: grid80x80_C444 8,930; grid72x72_C444 7,183; grid88x72_C444 8,320; grid96x80_C444 10,439; grid128x96_C444 17,004; target16V_C444 5,970; grid80x80_C444p10 9,017; grid80x80_C444p12 9,213. No committed artifact changed.
- Gates: Release CTest 25/25 in 321.59 s (`ctest_release_p3_8u.log`); Debug ASan CTest 25/25 in 2129.26 s (`ctest_asan_p3_8u.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8u.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8u.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8u.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8u.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8u.log`; doc unchanged); proof part 3 936 cases / 580.9 s (`size3_run_p3_8u.log`; per-run logs `size3_*_p3_8u.log`), part 4 1,392 cases / 865.8 s (`size4_run_p3_8u.log`; per-run logs `size4_*_p3_8u.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8u.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8u.log`).

Limits at P3-8u: CFL chroma search now runs on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves and the 8-bit 4:4:4 keyframe 8x8/16x16 lossy leaves (mapped full-resolution luma AC at Q3, TX_8X8/TX_16X16; named deviation, the pinned reference hardcodes 4:2:0); CFL is not searched on the 8-bit 64x64, 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4/4:2:2 or lossless leaves, and the HBD path has no CFL candidate at all (no HBD CFL kernels). Independent chroma UV mode search runs on the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64 and HBD 4:4:4 8x8/16x16 lossy leaves; 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4 64x64, HBD 4:2:2, monochrome, lossless and legacy stay UV_DC_PRED. Flat 4:4:4 chroma under directional luma selects the luma-conditioned cheapest UV mode (product_coding_loop.c:7710-7727); a DC-luma flat fixture picks UV_DC_PRED. Non-reduced tx sets, the ssim/ac_bias/update_skip_ctx_dc_sign_ctx arms, and the full reference-shaped HBD full-RD low-delay P decision remain open.

## CFL chroma search on the HBD (10/12-bit) 4:2:0 keyframe 8x8 and 16x16 lossy leaves (P3-8v) (2027-01-02)

P3-8l added the CFL candidate to the 8-bit 4:2:0 keyframe 8x8/16x16 leaves and P3-8m/P3-8n added the independent chroma UV mode search on the HBD 4:2:0 16x16/8x8 leaves, but the HBD path had no CFL candidate at all: there were no HBD CFL kernels and the HBD UV row kept cfl_allowed = 1 only as a symbol-only allowance. P3-8v adds the reference HBD 4:2:0 CFL path (svt_cfl_luma_subsampling_420_hbd_c, svt_cfl_predict_hbd_c, and the SVT_EFFECTIVE_HBD_MD arms of av1_cost_calc_cfl / md_cfl_rd_pick_alpha; product_coding_loop.c:3327-3631) to the HBD 10/12-bit 4:2:0 keyframe 8x8 (4x4 chroma, TX_4X4) and 16x16 (8x8 chroma, TX_8X8) lossy leaves. Both leaves now search CFL after the independent UV mode search, write the searched alphas when CFL wins, and emit the same zero-residual or coded residual through the fixed-emission HBD chroma chain. The HBD 64x64 leaf keeps cfl_allowed = 0; HBD 4:4:4 and 4:2:2 leaves stay independent-only.

- `src/l6_pipeline/md_cfl.h` (+10) / `src/l6_pipeline/md_cfl.cpp` (+30): HBD twins of the reference CFL kernels. `mdc::cflPredictHbd(const std::int16_t* pred_buf_q3, std::uint16_t* pred, std::int32_t pred_stride, std::uint16_t* dst, std::int32_t dst_stride, std::int32_t alpha_q3, std::int32_t bit_depth, std::int32_t width, std::int32_t height)` mirrors `svt_cfl_predict_hbd_c` (C_DEFAULT/cfl_c.c:45-58) over `get_scaled_luma_q0` (:16-20), adding the prediction to the base and clipping at the live bit depth (`clipPixelHighbd`, 10 or 12). `mdc::cflLumaSubsampling420Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)` mirrors `svt_cfl_luma_subsampling_420_hbd_c` (intra_prediction.c:437-445): each 2x2 luma sum enters at Q3 (`(a+b+c+d) << 1`) with rows at `kCflBufLine`. `getScaledLumaQ0`, `clipPixelHighbd`, `subtractAverage`, `cflIdxToAlpha` and the alpha CDF helpers are reused unchanged. `src/l6_pipeline/pipeline.cpp` (+356 / -30): new `struct CflHbdResult` and `template <int DB> void cflSearchHbd420(...)` shared by the HBD keyframe 16x16 (DB = 8, TX_8X8) and 8x8 (DB = 4, TX_4X4) 4:2:0 lossy leaves. AC: `mdc::cflLumaSubsampling420Hbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB)` then `mdc::subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db)` with `log2db = (DB == 4) ? 2 : 3` (mirrors compute_cfl_ac_components, product_coding_loop.c:3656-3661). `evalCflPlane(comp, alphaQ3, ...)` predicts over the DC base with `mdc::cflPredictHbd`, takes the residual, runs DCT_DCT (`fwdTxfm2d4x4N2` for DB = 4, `highbdFwdTxfmHb` for DB = 8), `quantizeFpHb`, `invTxfm2dAddHb`, SSE and `txbEstimateCoeffBits` with `txSizeInt` TX_4X4/TX_8X8 and `kComponentChromaCb`/`kComponentChromaCr` (mirrors the HBD arms of av1_cost_calc_cfl, :3375-3385 and :3449-3459). Alpha search mirrors `md_cfl_rd_pick_alpha` (:3500-3631): zero-alpha initialization over both joint signs of the other plane (PLANE_SIGN_TO_JOINT_SIGN :3494), alphabet c = 0..15 with alpha = +-(c + 1), `kCflItrTh = 2`, `me.cflAlphaFacBits` and the `me.intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]` mode cost; the final per-plane CFL full loop prices with `l16_rdo::getIntraUvFastRate(..., uvRateBs, uvRatePx, uvRatePx, px, py, true, 0, 0)` and `RDCOST(lam, cflBits + uvRateCfl, cflDist << 4)`. `chooseKeyframeChroma420Hb<DB>` gains trailing `lumaRecon = nullptr, lumaStride = 0`; its new `if constexpr (DB == 8)` CFL block runs only when `lumaRecon != nullptr && !chroma444`, builds the DC base with `predict(cands[0], dcPred)` and calls `cflSearchHbd420<DB>` with `BLOCK_16X16`/16; the independent winner keeps the leaf only when strictly cheaper (ties select CFL, check_best_indepedant_cfl :3850-3958). `chooseKeyframeChroma420Hb4` gains trailing `lumaRecon = nullptr, lumaStride = 0, lumaB = 0` and runs `cflSearchHbd420<4>` (`BLOCK_8X8`/8) only when `lumaRecon != nullptr`. `KeyframeChromaChoiceHb` and `KeyframeChromaChoiceHb4` gain `cflAlphaIdx` and `cflAlphaSigns`. In `encodeFrameKeyframeGridHbd10Q` the 16x16 and 8x8 leaf luma reconstructions (`invTxfm2dAddHb` over `choice.pred`, written to `reconY`) moved before the chroma search so the CFL candidate can read them; the 4:2:0 calls pass `lumaRec, 16` / `lumaRec, 8, 8`, the 4:4:4 calls keep the defaults (no mapped HBD 4:4:4 CFL). Emission: the UV mode symbol already uses `cfl_allowed = 1` for the 8x8/16x16 4:2:0 leaves (`rd_cost.c:483`); both HBD leaves now write the searched CFL alphas (`entropy::writeCflAlphas`) immediately after the UV mode symbol whenever the decoded UV mode is `UV_CFL_PRED`, before `writeUvAngleDelta`. The coefficient direction is `uv2y(UV_CFL_PRED) = DC_PRED`, the CFL tx type is DCT_DCT (`product_coding_loop.c:3750`), and the chroma reconstruction is the search's reconstructed CFL prediction. The 8-bit paths, the HBD 4:4:4/4:2:2/monochrome leaves and the HBD 64x64 leaves are unchanged.
- Named deviation / mapping note: the HBD 4:2:0 CFL is the reference geometry, not a 4:4:4-style mapped extension: AC is the reference 4:2:0 HBD subsampling (`intra_prediction.c:437-445`), prediction is `svt_cfl_predict_hbd_c` at the live bit depth, and the R-D search mirrors the `SVT_EFFECTIVE_HBD_MD` arms of av1_cost_calc_cfl / md_cfl_rd_pick_alpha (`product_coding_loop.c:3327-3631`). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL stays unsearched on the HBD 4:4:4/4:2:2 leaves (the mapped HBD 4:4:4 AC extension is deliberately not added in this slice) and on lossless leaves.
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+298 / -1): new `CflTarget420Hbd` struct, `cflRoundPow2Signed` and `cflTarget420Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta, patchW, patchH)` in the anonymous namespace before `}  // namespace`: flat mid-grey chroma base (`1 << (bd - 1)`), a first `hbdLumaTileBump` walk establishes the target leaf's luma reconstruction, AC via the reference HBD 4:2:0 subsampling + average subtraction, target `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, signs/index per `cfl_idx_to_alpha` / `CFL_SIGN_U/V`, optional `cornerDelta` patch (10-bit units, shifted by `bd - 10`). Seven new P3-8v cases at the end of the file: (1) 10-bit 16x16 CFL on 128x96 leaf 17 (U +4 / V -3: `signs == 6`, `idx == 0x32`, decoded `uvModes[17] == UV_CFL_PRED`, `uvAngles[17] == 0`, `cflSigns[17] == 6`, `cflIdx[17] == 0x32`, eobs 0/0, 64 chroma recon samples per plane diff 0); (2) 10-bit 16x16 zero-sign U plane (U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, U recon flat 512, V diff 0); (3) 10-bit 8x8 CFL on 72x72 leaf 17 (U +3 / V +2: `signs == 7`, `idx == 0x21`, eobs 0/0, 16 chroma samples per plane diff 0); (4) 10-bit 16x16 coded residual under CFL (`cornerDelta 160` on a 4x4 chroma patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[17] > 0`, `eobsV[17] > 0`); (5) flat chroma with luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) HBD 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`); (7) 12-bit 16x16 CFL with alphas +4/-3 (`signs == 6`, `idx == 0x32`, eobs 0/0, 64 chroma samples per plane diff 0). Fix-forward: the P3-8m `UV_H_PRED` horizontal-copy test now builds its base with constant 200 on the left and vertical 20/1000 stripes above (via `fillChroma420Hbd`), because the default-gradient base now makes the left neighbour (leaf 16) choose CFL and leaves a sloped left column; the port's chroma coefficient-bit estimate uses the fixed zero txb-skip context (pre-existing named limit), which can rank a one-coefficient H_PRED angle delta below the all-zero angle 0 when the column has slope; the striped base keeps the horizontal copy the unique zero-residual predictor and every H angle delta ties at eob 0 (angle 0 then wins on the angle-delta rate). The other P3-8m tests are unchanged.
- RED (`red_p3_8v_l6.log`, unmodified P3-8u pipeline + final 7-test file): 7 cases, 2 passed / 5 failed, 820 assertions, 476 passed / 344 failed. The 2 passes are the flat-chroma control (the old HBD leaves already emit UV_DC_PRED there) and the 64x64 never-CFL control. Failures on the old code (the HBD leaves emitted UV mode 0 and no CFL alphas): 10-bit 16x16 CFL 121 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobsU`/`eobsV` 5/5 vs 0/0, 56 U + 60 V recon mismatches); zero-sign U 60 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 3, `eobsV` 5 vs 0, 56 V recon mismatches, U recon already 512); 10-bit 8x8 CFL 27 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21 (33), `eobs` 5/5 vs 0/0, 12 U + 10 V recon mismatches); coded residual 3 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 >= 0, `cflIdx` -1 >= 0; eobs U/V > 0 already held under the old independent winner); 12-bit 16x16 CFL 133 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobs` 5/5 vs 0/0, 64 U + 64 V recon mismatches).
- GREEN (`green_p3_8v_l6.log`, P3-8v focus: 7 cases / 820 assertions; `green_p3_8v_p3_8m_l6.log`, P3-8m focus: 7 cases / 707 assertions). Full l6 (`green_p3_8v_l6_full.log`): 711/711 cases, 1,517,801 assertions (was 704/704, 1,516,981 at P3-8u), 48.1 s. Other suites (`suites_after_p3_8v.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8v.py` 94 cases plus 8 determinism re-checks, `cases=94 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8u CLI `av1_gpu_cli_p3_8u.exe`, new = P3-8v CLI `av1_gpu_cli_p3_8v.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 40 changed streams = 34 HBD 4:2:0 grid streams (10-bit 15: grid80x80 3,153 -> 3,153 B, grid72x72 2,575 -> 2,578 B, grid72x88 3,072 -> 3,072 B, grid128x96 5,995 -> 5,990 B, grid96x80 3,524 -> 3,524 B, grid80x96 3,672 -> 3,672 B, grid96x96 4,108 -> 4,109 B, grid72x104 4,396 -> 4,398 B, grid104x88 3,984 -> 3,983 B, grid88x88 3,365 -> 3,365 B, grid88x80 3,258 -> 3,258 B, grid72x80 2,968 -> 2,970 B, grid72x96 3,488 -> 3,489 B, grid88x96 3,787 -> 3,788 B, grid96x88 3,656 -> 3,656 B; 12-bit 19: grid80x80 3,263 -> 3,262 B, grid72x72 2,686 -> 2,701 B, grid88x72 2,965 -> 2,985 B, grid72x88 3,219 -> 3,219 B, grid128x96 6,294 -> 6,298 B, grid96x80 3,624 -> 3,631 B, grid80x96 3,817 -> 3,808 B, grid96x96 4,258 -> 4,261 B, grid104x72 3,506 -> 3,518 B, grid72x104 4,521 -> 4,493 B, grid104x88 4,114 -> 4,118 B, grid88x88 3,494 -> 3,505 B, grid88x80 3,390 -> 3,400 B, grid72x80 3,122 -> 3,121 B, grid80x72 2,856 -> 2,865 B, grid72x96 3,691 -> 3,686 B, grid96x72 3,227 -> 3,244 B, grid88x96 3,953 -> 3,958 B, grid96x88 3,754 -> 3,761 B) plus the 6 explicit HBD CFL targets (target16_10_43 747 -> 742 B, target16_10_zeroU 745 -> 743 B, target8_10_32 556 -> 553 B, target16_10_coded 767 -> 767 B, target16_12_43 779 -> 774 B, target8_12_32 608 -> 604 B; every target recon changed, luma SSE unchanged); 54 controls byte-identical: HBD 4:2:0 grids made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192 at 10 and 12 bit), 6 HBD 4:2:0 grids where the searched CFL candidate loses on every leaf (10-bit 88x72, 104x72, 104x104, 80x72, 96x72; 12-bit 104x104), all 8-bit streams (4:2:0/4:4:4/4:2:2/mono), HBD 4:4:4/4:2:2/monochrome grids, and 8-bit and HBD lossless. Determinism bytes: grid80x80_C420p10 3,153; grid72x72_C420p10 2,578; grid128x96_C420p10 5,990; grid80x80_C420p12 3,262; target16_10_43 742; target8_10_32 553; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444 8,930. No committed artifact changed.
- Gates: Release CTest 25/25 in 325.69 s (`ctest_release_p3_8v.log`); Debug ASan CTest 25/25 in 2179.95 s (`ctest_asan_p3_8v.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8v.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8v.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8v.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8v.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8v.log`; doc unchanged); proof part 3 936 cases / 580.1 s (`size3_run_p3_8v.log`; per-run logs `size3_*_p3_8v.log`), part 4 1,392 cases / 882.0 s (`size4_run_p3_8v.log`; per-run logs `size4_*_p3_8v.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8v.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8v.log`).

Limits at P3-8v: CFL chroma search now runs on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves, the 8-bit 4:4:4 keyframe 8x8/16x16 lossy leaves (mapped full-resolution luma AC at Q3, TX_8X8/TX_16X16) and the HBD (10/12-bit) 4:2:0 keyframe 8x8/16x16 lossy leaves (reference HBD 4:2:0 subsampling and bit-depth-clipped prediction, TX_4X4/TX_8X8); CFL is not searched on the 8-bit 64x64, 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4/4:2:2 (the mapped HBD 4:4:4 AC extension is not added), HBD 64x64 or lossless leaves. Independent chroma UV mode search runs on the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64 and HBD 4:4:4 8x8/16x16 lossy leaves; 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4 64x64, HBD 4:2:2, monochrome, lossless and legacy stay UV_DC_PRED. The chroma coefficient-bit estimate uses the fixed zero skip/dc-sign contexts (pre-existing), and the full reference-shaped HBD full-RD low-delay P decision, non-reduced tx sets and the ssim/ac_bias/update_skip_ctx arms remain open. Flat 4:4:4 chroma under directional luma selects the luma-conditioned cheapest UV mode (product_coding_loop.c:7710-7727); a DC-luma flat fixture picks UV_DC_PRED. The HBD 4:4:4 8x8/16x16 CFL candidate named here as not searched was fixed forward by P3-8w (the HBD path now searches the mapped 4:4:4 CFL on those leaves; the HBD 4:2:2 path still has no CFL candidate, the HBD 4:4:4 64x64 leaf keeps cfl_allowed 0, and the mapped HBD 4:4:4 AC extension is now implemented for the 8x8/16x16 leaves).

## CFL chroma search on the HBD (10/12-bit) 4:4:4 keyframe 8x8 and 16x16 lossy leaves (P3-8w) (2027-01-02)

P3-8u added the mapped 4:4:4 CFL candidate to the 8-bit keyframe 8x8/16x16 leaves and P3-8v added the reference HBD 4:2:0 CFL candidate to the HBD 4:2:0 leaves, but the HBD 4:4:4 leaves still ran independent chroma search only: there was no HBD 4:4:4 luma AC input, chooseKeyframeChroma420Hb kept the CFL block gated on !chroma444, and the 4:4:4 call sites passed lumaRecon = nullptr. P3-8w adds the mapped HBD 4:4:4 AC input (cflLuma444Hbd: full-resolution uint16 luma << 3, the HBD twin of the P3-8u mapped 8-bit input) and generalizes the HBD CFL search to DB = 16 (16x16 chroma block, TX_16X16) so the HBD 10/12-bit 4:4:4 keyframe 8x8 (8x8 chroma, TX_8X8) and 16x16 leaves search CFL after the independent UV mode search, write the searched alphas when CFL wins, and reconstruct from the search's prediction. The HBD 4:4:4 64x64 leaf keeps cfl_allowed = 0; HBD 4:2:2 leaves stay independent-only; the HBD 4:2:0 path is byte-identical.

- `src/l6_pipeline/md_cfl.h` (+7) / `src/l6_pipeline/md_cfl.cpp` (+15): `mdc::cflLuma444Hbd(const std::uint16_t* input, std::int32_t input_stride, std::int16_t* output_q3, std::int32_t width, std::int32_t height)`, the HBD twin of the P3-8u mapped `cflLuma444Lbd`: every uint16 luma reconstruction sample enters the AC buffer at Q3 (`input[i] << 3`, no subsampling; 4095 << 3 = 32760 fits int16) with rows at `kCflBufLine`; `subtractAverage` then removes the block average. `cflPredictHbd`, `cflLumaSubsampling420Hbd`, `getScaledLumaQ0`, `clipPixelHighbd`, `subtractAverage`, `cflIdxToAlpha` and the alpha CDF helpers are reused unchanged. `src/l6_pipeline/pipeline.cpp` (+72 / -48): `cflSearchHbd420<DB>` is renamed `cflSearchHbd<DB>` and takes a trailing `bool chroma444` before the result pointer. AC: `chroma444` selects `mdc::cflLuma444Hbd(lumaRecon, lumaStride, acQ3, DB, DB)` (the mapped full-resolution uint16 luma at Q3) and otherwise keeps `mdc::cflLumaSubsampling420Hbd(lumaRecon, lumaStride, acQ3, lumaB, lumaB)`; `subtractAverage(acQ3, DB, DB, (DB * DB) >> 1, 2 * log2db)` with `log2db = (DB == 4) ? 2 : ((DB == 8) ? 3 : 4)` (DB = 16 uses num_pel_log2 8). The forward/inverse tx sizes generalize to TX_4X4 (DB = 4, `fwdTxfm2d4x4N2`), TX_8X8 (DB = 8) and TX_16X16 (DB = 16), both through `highbdFwdTxfmHb` for DB > 4, and `txbEstimateCoeffBits` uses the matching `txSizeInt`/`txSizeUv`; `CflHbdResult` arrays grow from 64 to 256 entries so the DB = 16 copy of `qc`/`dq`/`pred` fits. `chooseKeyframeChroma420Hb<DB>` now runs the CFL block for `DB == 8 || DB == 16` whenever `lumaRecon != nullptr` (dropping the `!chroma444` gate): the independent winner keeps the leaf only when strictly cheaper (ties select CFL, check_best_indepedant_cfl :3850-3958). The `getIntraUvFastRate` block size is `BLOCK_16X16`/16 when `DB == 16 || !chroma444` and `BLOCK_8X8`/8 for the 4:4:4 8x8 leaf. In `encodeFrameKeyframeGridHbd10Q` the 4:4:4 8x8/16x16 call sites now pass the leaf's `lumaRec` (stride 8/16) instead of the defaults; the 4:2:0 calls are unchanged apart from the rename. The already generic emission writes `entropy::writeCflAlphas` for the 4:4:4 choice where `chosenUv == UV_CFL_PRED` and reconstructs from the search's `qc`/`pred` with DCT_DCT. Emission: the 4:4:4 leaf UV mode symbol already uses `cfl_allowed = 1` (`rd_cost.c:483`); the 16x16 and 8x8 leaf writers already emitted `entropy::writeCflAlphas` after `writeUvMode` whenever the chosen UV mode is `UV_CFL_PRED` (generic `chromaChosen || chroma444Chosen` branch, used since P3-8v), before `writeUvAngleDelta`, and the 4:4:4 reconstruction path emits each plane's coefficients with `uv2y(UV_CFL_PRED) = DC_PRED`, DCT_DCT and the search's reconstructed prediction. The 4:2:0 HBD path, all 8-bit paths, HBD 4:2:2/monochrome leaves and the HBD 4:4:4 64x64 leaves are byte-identical.
- Named deviation / mapping note: the reference hardcodes 4:2:0 luma subsampling (`intra_prediction.c:421-431` 8-bit, `:437-445` HBD), so the HBD 4:4:4 AC input is a mapped extension exactly parallel to the P3-8u 8-bit mapping: every full-resolution uint16 luma sample enters at Q3 (`luma << 3`, fitting int16 for 10 and 12 bit) and `subtractAverage` removes the block average with `num_pel_log2 = 2 * log2(db)` (db 8 -> 6, 16 -> 8); prediction is the reference `svt_cfl_predict_hbd_c` at the live bit depth (`cfl_c.c:45-58`), the alpha search is `md_cfl_rd_pick_alpha` (`product_coding_loop.c:3500-3631`), and the comparison with the independent winner is `check_best_indepedant_cfl` (:3850-3958). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL stays unsearched on the HBD 4:2:2 leaves, the HBD 4:4:4 64x64 leaf (`cfl_allowed = 0`) and lossless leaves.
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+264): new `CflTarget444Hbd` struct and `cflTarget444Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta, patchW, patchH)` in the anonymous namespace beside `cflTarget420Hbd`: flat mid-grey 4:4:4 chroma base (`1 << (bd - 1)`), a first `hbdLumaTileBump` walk establishes the target leaf's luma reconstruction, AC as `uint16 luma << 3` with average subtraction `num_pel_log2 = 2 * log2(db)` (8 -> 6, 16 -> 8, 64 -> 12), target `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, signs/index per `cfl_idx_to_alpha` / `CFL_SIGN_U/V`, optional `cornerDelta` patch (10-bit units, shifted by `bd - 10`). Seven new P3-8w cases at the end of the file: (1) 10-bit 4:4:4 16x16 CFL on 80x80 leaf 9 (U +4 / V -3: `signs == 6`, `idx == 0x32`, decoded `uvModes[9] == UV_CFL_PRED`, `uvAngles[9] == 0`, `cflSigns[9] == 6`, `cflIdx[9] == 0x32`, eobs 0/0, 256 chroma recon samples per plane diff 0); (2) 10-bit 16x16 zero-sign U plane (U 0 / V +4: `signs == 1`, `idx == 0x03`, eobs 0/0, U recon flat 512, V diff 0); (3) 10-bit 4:4:4 8x8 CFL on 72x72 leaf 17 (U +3 / V +2: `signs == 7`, `idx == 0x21`, eobs 0/0, 64 chroma samples per plane diff 0); (4) 10-bit 16x16 coded residual under CFL (`cornerDelta 160` on a 4x4 chroma patch: `UV_CFL_PRED`, `cflSigns >= 0`, `cflIdx >= 0`, `eobsU[9] > 0`, `eobsV[9] > 0`); (5) flat 4:4:4 chroma with luma AC keeps the independent `UV_DC_PRED` winner (`cflSigns == -1`, `cflIdx == -1`, eobs 0/0); (6) HBD 4:4:4 64x64 leaf never selects CFL on 128x128 leaf 3 even for a CFL-like target (`uvModes[3] != UV_CFL_PRED`, `cflSigns == -1`, `cflIdx == -1`); (7) 12-bit 4:4:4 16x16 CFL with alphas U +3 / V -3 (`signs == 6`, `idx == 0x22`, eobs 0/0, 256 chroma samples per plane diff 0). Fix-forward: the first 12-bit draft used U +4 / V -3 and failed after the implementation because `md_cfl_rd_pick_alpha`'s reference early exit (`c > itr_th (2) && progress < c`, `product_coding_loop.c:3566-3568`) can stop before U `c = 3` on the 12-bit 16x16 block, selecting U alpha 0 / V alpha 3 (`cflIdx` 0x02) with a coded U residual; the 12-bit fixture now uses alphas inside `itr_th` reach and a comment records that reference search behavior. The 10-bit 16x16 case still reaches `c = 3` and pins U +4. No existing P3-8r/P3-8t/P3-8v test was changed.
- RED (`red_p3_8w_l6.log`, unmodified P3-8v pipeline + final 7-test file): 7 cases, 2 passed / 5 failed, 2,003 assertions, 962 passed / 1,041 failed. The 2 passes are the flat-chroma control (the old HBD 4:4:4 leaves already emit UV_DC_PRED there) and the 64x64 never-CFL control. Failures on the old code (the HBD 4:4:4 leaves emitted UV mode 0 and no CFL alphas): 10-bit 16x16 CFL 292 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobsU`/`eobsV` 5/5 vs 0/0, 196 U + 91 V recon mismatches); zero-sign U 200 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 3, `eobsV` 5 vs 0, 196 V recon mismatches, U recon already 512); 10-bit 8x8 CFL 101 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21 (33), `eobs` 5/5 vs 0/0, 52 U + 44 V recon mismatches); coded residual 3 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 >= 0, `cflIdx` -1 >= 0; eobs U/V > 0 already held under the old independent winner); 12-bit 16x16 CFL 445 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32 (50), `eobs` 5/5 vs 0/0, 246 U + 194 V recon mismatches).
- GREEN (`green_p3_8w_l6.log`, P3-8w focus: 7 cases / 2,003 assertions; `green_p3_8w_rtv_l6.log`, P3-8r/P3-8t/P3-8v focus: 27 cases / 2,974 assertions). Full l6 (`green_p3_8w_l6_full.log`): 718/718 cases, 1,519,804 assertions (was 711/711, 1,517,801 at P3-8v), 48.3 s. Other suites (`suites_after_p3_8w.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8w.py` 125 cases plus 8 determinism re-checks, `cases=125 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8v CLI `av1_gpu_cli_p3_8v.exe`, new = P3-8w CLI `av1_gpu_cli_p3_8w.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 60 changed streams = 54 HBD 4:4:4 grid streams (10-bit 27: grid80x80 9,017 -> 9,018 B, grid96x80 10,558 -> 10,561 B, grid72x80 8,049 -> 8,048 B, grid88x80 9,476 -> 9,471 B, grid80x96 10,539 -> 10,538 B, grid96x96 12,163 -> 12,166 B, grid88x72 8,423 -> 8,416 B, grid72x88 8,441 -> 8,439 B, grid96x72 9,554 -> 9,552 B, grid88x88 9,869 -> 9,860 B, grid104x88 13,374 -> 13,378 B, grid72x72 7,256 -> 7,255 B, grid104x72 11,920 -> 11,919 B, grid72x104 12,694 -> 12,697 B, grid128x96 17,140 -> 17,144 B, grid80x72 7,993 -> 7,991 B, grid96x88 10,982 -> 10,985 B, grid88x96 11,017 -> 11,009 B, grid72x96 9,405 -> 9,408 B, grid104x80 12,937 -> 12,947 B, grid80x88 9,416 -> 9,413 B, grid88x104 14,411 -> 14,394 B, grid72x112 13,211 -> 13,212 B, grid112x72 12,064 -> 12,063 B, grid80x104 13,850 -> 13,844 B, grid112x80 13,412 -> 13,416 B, grid80x112 14,588 -> 14,584 B; 12-bit 27: grid80x80 9,213 -> 9,303 B, grid96x80 10,838 -> 10,910 B, grid72x80 8,297 -> 8,358 B, grid88x80 9,753 -> 9,884 B, grid80x96 10,847 -> 10,886 B, grid96x96 12,572 -> 12,622 B, grid88x72 8,584 -> 8,733 B, grid72x88 8,725 -> 8,773 B, grid96x72 9,742 -> 9,814 B, grid88x88 10,200 -> 10,295 B, grid104x88 13,716 -> 13,736 B, grid72x72 7,419 -> 7,445 B, grid104x72 12,019 -> 12,043 B, grid72x104 12,826 -> 12,872 B, grid128x96 17,661 -> 17,649 B, grid80x72 8,134 -> 8,202 B, grid96x88 11,319 -> 11,382 B, grid88x96 11,406 -> 11,506 B, grid72x96 9,806 -> 9,845 B, grid104x80 13,225 -> 13,246 B, grid80x88 9,674 -> 9,743 B, grid88x104 14,582 -> 14,678 B, grid72x112 13,344 -> 13,381 B, grid112x72 12,267 -> 12,301 B, grid80x104 13,992 -> 14,000 B, grid112x80 13,765 -> 13,802 B, grid80x112 14,713 -> 14,767 B) plus 6 explicit mapped HBD 4:4:4 CFL targets (target444_16_10_43 749 -> 741 B, target444_16_10_zeroU 745 -> 742 B, target444_8_10_32 556 -> 552 B, target444_16_10_coded 791 -> 790 B, target444_16_12_33 781 -> 774 B, target444_8_12_32 609 -> 604 B; every target recon changed, luma SSE unchanged); 65 controls byte-identical: HBD 4:4:4 grids made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128 and the 104x104 layout at 10 and 12 bit), 30 HBD 4:2:0 grid streams (15 at 10-bit and 15 at 12-bit; the HBD 4:2:0 path is unchanged by P3-8w), 8-bit 4:4:4/4:2:0/4:2:2/monochrome grids, HBD 4:2:2/monochrome grids, and HBD and 8-bit lossless. Determinism bytes: grid80x80_C444p10 9,018; grid72x72_C444p10 7,255; grid128x96_C444p10 17,144; grid80x80_C444p12 9,303; target444_16_10_43 741; target444_8_10_32 552; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444 8,930. No committed artifact changed.
- Gates: Release CTest 25/25 in 327.11 s (`ctest_release_p3_8w.log`); Debug ASan CTest 25/25 in 2160.04 s (`ctest_asan_p3_8w.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8w.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8w.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8w.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8w.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8w.log`; doc unchanged); proof part 3 936 cases / 584.2 s (`size3_run_p3_8w.log`; per-run logs `size3_*_p3_8w.log`), part 4 1,392 cases / 858.3 s (`size4_run_p3_8w.log`; per-run logs `size4_*_p3_8w.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8w.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8w.log`).

Limits at P3-8w: CFL chroma search now runs on the 8-bit 4:2:0 keyframe 8x8/16x16 lossy leaves, the 8-bit 4:4:4 keyframe 8x8/16x16 lossy leaves (mapped full-resolution luma AC at Q3, TX_8X8/TX_16X16), the HBD (10/12-bit) 4:2:0 keyframe 8x8/16x16 lossy leaves (reference HBD 4:2:0 subsampling and bit-depth-clipped prediction, TX_4X4/TX_8X8) and the HBD (10/12-bit) 4:4:4 keyframe 8x8/16x16 lossy leaves (mapped full-resolution uint16 luma AC at Q3, TX_8X8/TX_16X16); CFL is not searched on the 8-bit 64x64, 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:2:2, HBD 64x64 (4:2:0 or 4:4:4) or lossless leaves. Independent chroma UV mode search runs on the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64 and HBD 4:4:4 8x8/16x16 lossy leaves; 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:4:4 64x64, HBD 4:2:2, monochrome, lossless and legacy stay UV_DC_PRED. The chroma coefficient-bit estimate uses the fixed zero skip/dc-sign contexts (pre-existing), and the full reference-shaped HBD full-RD low-delay P decision, non-reduced tx sets and the ssim/ac_bias/update_skip_ctx arms remain open. Flat 4:4:4 chroma under directional luma selects the luma-conditioned cheapest UV mode (product_coding_loop.c:7710-7727); a DC-luma flat fixture picks UV_DC_PRED. The 8-bit 4:2:2 8x8/16x16 independent chroma search named here as not searched was fixed forward by P3-8x (the 8-bit 4:2:2 8x8/16x16 leaves now run the mapped independent chroma UV mode search at 4x8/8x16 chroma with TX_4X8/TX_8X16; the 8-bit 4:2:2 64x64 leaves keep UV_DC_PRED and CFL remains unsearched on the 4:2:2 leaves).

## independent chroma UV mode search on the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8x) (2027-01-02)

P3-8i..P3-8k added the independent chroma UV mode search on the 8-bit 4:2:0 keyframe 8x8/16x16/64x64 leaves, P3-8m/P3-8n/P3-8p on the HBD 4:2:0 leaves, P3-8q/P3-8s/P3-8r/P3-8t on the 4:4:4 leaves, but every 8-bit 4:2:2 lossy leaf still emitted fixed UV_DC_PRED (one TX_8X16 / TX_4X8 DCT_DCT TU per plane, 64x64 leaves two TX_32X32 TUs). P3-8x maps the same 61-candidate independent search to 4:2:2 geometry: a 16x16 luma leaf has an 8x16 chroma block at half-width/full-height coordinates (BLOCK_8X16, TX_8X16, 128 coefficients) and an 8x8 leaf has a 4x8 chroma block (BLOCK_4X8, TX_4X8, 32 coefficients), with the luma 8x8/16x16 top-right/bottom-left availability, the reference stable sort and 16+DC full loop, the UV-derived tx type, chroma reconstruction SSE and coefficient bits, and the UV fast rate at the mapped luma row. The 4:2:2 64x64 leaf keeps its UV_DC_PRED fallback; CFL is not searched on 4:2:2 yet; 4:2:0, 4:4:4, HBD, monochrome, lossless and the legacy path are unchanged.

- `src/l6_pipeline/pipeline.cpp` (+366 / -6): new `KeyframeChromaChoiceRectT<CW, CH>` struct beside `KeyframeChromaChoiceT<DB>` carrying `uvMode`, `angle`, `txType`, `eobU`/`eobV`, `qcU`/`dqU`/`qcV`/`dqV` and `predU`/`predV` with `CW * CH` entries (128 for the 16x16 leaf's 8x16 chroma block, 32 for the 8x8 leaf's 4x8 block). New `chooseKeyframeChroma422<CW, CH, LB>(g, px, py, lumaRow, hasTop, hasLeft)` after `chooseKeyframeChroma420`: the chroma block sits at half-width/full-height coordinates (`uvX = px / 2`, `uvY = py`), `CW`/`CH` = 8/16 at `LB = 16` and 4/8 at `LB = 8`; `haveTR`/`haveBL` come from `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx` at the luma `px, py, LB` and the counts are clamped to the chroma block and frame edge (`nTR = min(CW, g.cw - (uvX + CW))`, `nBL = min(CH, g.ch - (uvY + CH))`, `nTop = CW`, `nLeft = CH`; mapped luma 8x8/16x16 availability). The neighbour UV modes come from `g.uvModeAbove[uvmiCol]` / `g.uvModeLeft[uvmiRow]` through `intra::uv2y`. The candidate set and search mirror the 4:2:0 search: 61 candidates (13 UV modes `UV_DC_PRED`..`UV_PAETH_PRED`, 7 angle deltas `-3`..`+3` for the eight directional `UV_V_PRED`..`UV_D67_PRED`), fast loop `analysis::variance8x16` (LB = 16) or `analysis::variance4x8` (LB = 8) summed over Cb and Cr plus the reference stable selection sort, a 16-candidate full loop with `UV_DC_PRED` always tested, `intra::buildIntraPredictorsUv` at `CW x CH`, `l16_rdo::getIntraUvTxType(uv, txSizeInt, 1)`, `fwdTxfm2d8x16`/`quantizeFp8x16`/`invTxfm2dAdd8x16` with `g.uscan8x16` (TX_8X16) or `fwdTxfm2d4x8`/`quantizeFp4x8`/`invTxfm2dAdd4x8` with `g.uscan4x8` (TX_4X8), `txbEstimateCoeffBits` (`txSizeInt` = `txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = the UV-derived tx type, `kComponentChroma`), `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, false, 0, 0)` and cost `RDCOST(g.txtLambda, tout.cb + tout.cr + uvRate, sse << 4)` with strict `<` (ties keep the earlier candidate). Wiring: `encodeKeyframeGridLeaf16` and `encodeKeyframeGridLeaf8` run the mapped search after the 4:4:4 block and before the 4:2:0 block when `!g.monochrome && g.chroma422 && g.txtTables != nullptr` into `KeyframeChromaChoiceRectT<8, 16>` / `<4, 8>`, with `lumaRow` = `fimodeToIntraMode[choice.filterIntra]` for filter-intra and `choice.mode` otherwise. The chosen UV mode and angle feed `writeUvMode` and `writeUvAngleDelta` (the condition gains `chroma422Chosen`; CFL alphas stay limited to the 4:2:0/4:4:4 CFL paths). The chosen 4:2:2 path updates `g.uvModeAbove`/`g.uvModeLeft` for the chroma mi units (2x4 for the 8x16 block, 1x2 for the 4x8 block), stores `coeffs[idx * 2048 + i]` (i < 128 or i < 32) and the eob, emits `writeBlockCoeffs(..., g.uscan8x16, TX_8X16, BLOCK_8X16, ...)` or `(..., g.uscan4x8, TX_4X8, BLOCK_4X8, ...)` with `COMPONENT_CHROMA`, `uv2y(uvMode)` and the choice's tx type, reconstructs 8x16/4x8 chroma from `predU`/`predV`, and returns; the old 4:2:2 DC fallback loops remain the `else` path. Emission: the 4:2:2 leaf UV mode and angle use the existing `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (BLOCK_16X16 / BLOCK_8X8) symbols with the chosen independent mode and angle; the chroma coefficient writer uses the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` path and the UV-derived tx type. The 4:2:2 64x64 leaf fallback (`UV_DC_PRED`, two TX_32X32 TUs per plane), all 4:2:0 and 4:4:4 leaves, HBD 4:2:2/4:4:4/4:2:0/monochrome leaves, lossless and the legacy path are byte-identical.
- Named deviation / mapping note: the pinned SVT reference hardcodes 4:2:0 chroma subsampling in its intra chroma predictor and independent-mode search (`enc_intra_prediction.c:442-443` ss_x = ss_y = 1, `product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:2:2 geometry (ss_x = 1, ss_y = 0), not a verbatim SVT 4:2:2 path. The mapped chroma availability is the luma 8x8/16x16 `have_tr`/`have_bl` decision because `svt_aom_intra_has_top_right` and `svt_aom_intra_has_bottom_left` keep the same plane_bw/bh ratios at 4:2:2 (`intra_prediction.c:705-761`, `:967-1035`), with counts clamped to the chroma block size and frame edge (`reconintra.c:1739-1754`, `:1804-1820`). Pre-existing model limits carry over: the chroma coefficient-bit estimate runs with the fixed zero skip/dc-sign contexts (no frame-adaptive CDF update), and the full reference-shaped HBD full-RD low-delay P decision remains open. CFL is not searched on the 4:2:2 leaves yet; the 4:2:2 64x64 leaf keeps its `UV_DC_PRED` TX_32X32 fallback.
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+762 / -10): `runWalk` gains trailing `bool chroma444 = false, bool chroma422 = false` (4:2:2 sets `cw = W / 2`, `ch = H`, `chromaSlots = 2`); `ReadCtx` gains `bool chroma422` and scans `uscan8x16[128]` / `uscan4x8[32]`; `readBack` gains the trailing 4:2:2 flags. `ReadCtx::leaf`'s 4:2:2 read-back decodes b == 64 as two TX_32X32 TUs per plane stacked vertically (BLOCK_32X64, DC_PRED, uscan32, coeffs `((idx * 2 + tuIdx) * 1024) + i`), b == 16 as one TX_8X16 TU per plane (BLOCK_8X16, searched uvDir, uscan8x16, coeffs `idx * 2048 + i` i < 128) and b == 8 as one TX_4X8 TU per plane (BLOCK_4X8, searched uvDir, uscan4x8, coeffs `idx * 2048 + i` i < 32), checking eob/coeffs/chromaEnergy. New `ChromaTarget422` struct and `chromaTarget422(W, H, px, py, uvMode, angle, cornerDelta = 0, uBase = nullptr, vBase = nullptr, patchW = 1, patchH = 1)` beside `cflTarget420`: a base 4:2:2 walk establishes the reconstructed neighbour edges, the target leaf's chroma block is `lumaB / 2 x lumaB` at half-width/full-height coordinates, the helper mirrors the luma 8x8/16x16 top-right/bottom-left tables and the chroma frame-edge clamps, the prediction is `buildIntraPredictorsUv` at that block size, and the target chroma is the optional base plane (steep gradient `x * 25 + y * 7 + 29`, or `y * 25 + x * 7 + 29` for H) overwritten with the predictor, plus an optional `patchW x patchH` +160 patch at the top-left. Seventeen new cases: 16x16 (V on the steep horizontal gradient, H on the steep vertical gradient, PAETH, angle -3, coded residual V + 4x4 +160 patch on the steep horizontal base, flat 4:2:2 chroma DC control, TR D45 on a non-rightmost leaf, BL D203 on a left-column leaf) and 8x8 (V, H, PAETH, angle -3, coded residual V + 2x2 +160 patch, flat DC control, TR D45, BL D203), plus a 4:2:2 64x64 leaf control that keeps UV_DC_PRED. Fix-forward: the first H fixture used the horizontal gradient `x * 25 + y * 7 + 29` and the first 16x16 coded-residual fixture used the default shallow 4:2:2 base (`x * 7 + y * 3 + 29`); both failed after the implementation because the exact copy's candidate SSE was zero but the frame-start default `txb_skip_cdf` makes the all-zero TX_8X16 chroma estimate about 3,243 units per plane (on the 16x16 residual fixture UV_DC_PRED won RD 23,399,760 vs 24,814,477 at the shallow base). The H fixture now uses the steep mirror gradient `y * 25 + x * 7 + 29` and both coded-residual fixtures use the steep horizontal base `x * 25 + y * 7 + 29` with the 4x4 (16x16) / 2x2 (8x8) +160 patch (comments in the tests record the RD reason). No existing P3-8i..P3-8w test was changed.
- RED (`red_p3_8x_l6.log`, unmodified P3-8w pipeline + final 17-test file): 17 cases, 3 passed / 14 failed, 4,784 assertions, 4,735 passed / 49 failed. The 3 passes are the flat 4:2:2 16x16 control, the flat 4:2:2 8x8 control and the 4:2:2 64x64 control (the old code already emits UV_DC_PRED there). Failures on the old code (every 4:2:2 leaf emitted UV mode 0 with DC_PRED residuals): 16x16 V 4 checks (`uvModes` 0 vs 1, `eobsU`/`eobsV` 29/29 vs 0/0, chroma diff 144), 16x16 H 4 (`uvModes` 0 vs 2, eobs 100/100, diff 168), 16x16 PAETH 4 (`uvModes` 0 vs 12, eobs 13/13, diff 189), 16x16 angle delta 4 (`uvModes` 0 vs 1, `uvAngles` 0 vs -3, eobs 8/8), 16x16 coded residual 1 (`uvModes` 0 != 0), 16x16 TR 4 (`uvModes` 0 vs 3, eobs 19/19, diff 208), 16x16 BL 4 (`uvModes` 0 vs 7, eobs 27/27, diff 203); 8x8 V 4 (`uvModes` 0 vs 1, eobs 7/7, diff 48), 8x8 H 4 (`uvModes` 0 vs 2, eobs 3/3, diff 4), 8x8 PAETH 3 (`uvModes` 0 vs 12, eobs 5/5), 8x8 angle delta 4 (`uvModes` 0 vs 1, `uvAngles` 0 vs -3, eobs 4/4), 8x8 coded residual 1 (`uvModes` 0 != 0), 8x8 TR 4 (`uvModes` 0 vs 3, eobs 6/6, diff 51), 8x8 BL 4 (`uvModes` 0 vs 7, eobs 14/14, diff 56).
- GREEN (`green_p3_8x_l6.log`, P3-8x focus: 17 cases / 4,784 assertions). Full l6 (`green_p3_8x_l6_full.log`): 735/735 cases, 1,524,588 assertions (was 718/718, 1,519,804 at P3-8w), 49.0 s. Other suites (`suites_after_p3_8x.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8x.py` 85 cases plus 9 determinism re-checks, `cases=85 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8w CLI `av1_gpu_cli_p3_8w.exe`, new = P3-8x CLI `av1_gpu_cli_p3_8x.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 34 changed streams = 27 8-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (grid80x80 4,975 -> 4,901 B, grid96x80 5,827 -> 5,659 B, grid72x80 4,573 -> 4,498 B, grid88x80 5,291 -> 5,149 B, grid80x96 5,864 -> 5,729 B, grid96x96 6,804 -> 6,581 B, grid88x72 4,686 -> 4,574 B, grid72x88 4,807 -> 4,709 B, grid96x72 5,183 -> 5,018 B, grid88x88 5,529 -> 5,359 B, grid104x88 7,527 -> 7,343 B, grid72x72 4,128 -> 4,085 B, grid104x72 6,536 -> 6,454 B, grid72x104 7,164 -> 7,148 B, grid128x96 9,497 -> 9,283 B, grid80x72 4,422 -> 4,346 B, grid96x88 6,123 -> 5,900 B, grid88x96 6,198 -> 6,004 B, grid72x96 5,337 -> 5,217 B, grid104x80 7,235 -> 7,102 B, grid80x88 5,240 -> 5,111 B, grid88x104 8,135 -> 8,017 B, grid72x112 7,431 -> 7,413 B, grid112x72 6,891 -> 6,805 B, grid80x104 7,744 -> 7,679 B, grid112x80 7,576 -> 7,451 B, grid80x112 8,173 -> 8,120 B) plus 7 explicit 8-bit 4:2:2 chroma targets whose target leaf chroma is the exact independent predictor of its reconstructed edges (target422_16_V 3,443 -> 3,379 B, target422_16_H 3,459 -> 3,379 B, target422_16_PAETH 3,521 -> 3,379 B, target422_8_V 2,631 -> 2,549 B, target422_8_H 2,638 -> 2,549 B, target422_16_V_coded 3,515 -> 3,470 B, target422_8_V_coded 2,650 -> 2,576 B; the coded targets add a +160 top-left patch; every target recon changed, luma SSE unchanged); 51 controls byte-identical: 12 8-bit 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192, 192x192, 104x104, 104x64, 64x104, 104x128 and 128x104, where the 64x64 leaf keeps the UV_DC_PRED TX_32X32 fallback), 8-bit 4:2:0/4:4:4/monochrome grids (6 at 80x80/72x72 plus 4 more 4:2:0 shapes 128x128/72x88/96x80/80x96 and 3 more 4:4:4 shapes 96x80/88x72/128x96), 10 HBD 4:2:2 grids (five 10-bit and five 12-bit), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 6 lossless streams (8-bit 4:2:2/4:4:4/4:2:0, 10-bit 4:4:4/4:2:2, 12-bit 4:2:0). Determinism bytes: grid80x80_C422 4,901; grid72x72_C422 4,085; grid128x96_C422 9,283; target422_16_V 3,379; target422_8_V 2,549; target422_16_V_coded 3,470; ctrl_grid128x128_C422 13,756; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444p10 9,018. No committed artifact changed.
- Gates: Release CTest 25/25 in 320.24 s (`ctest_release_p3_8x.log`); Debug ASan CTest 25/25 in 2197.94 s (`ctest_asan_p3_8x.log`; pre-existing `golden_gen` link/compile errors in `asan_build_p3_8x.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8x.txt` 920,796 B / 442 lines, sha 6156095278... diff 0; `gate_after_p3_8x.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8x.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8x.log`; doc unchanged); proof part 3 936 cases / 563.5 s (`size3_run_p3_8x.log`; per-run logs `size3_*_p3_8x.log`), part 4 1,392 cases / 865.6 s (`size4_run_p3_8x.log`; per-run logs `size4_*_p3_8x.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8x.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8x.log`).

Limits at P3-8x: independent chroma UV mode search runs on the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, 8-bit 4:2:2 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64 and HBD 4:4:4 8x8/16x16 lossy leaves; the 8-bit 4:2:2 64x64 leaves, 8-bit 4:4:4 64x64, HBD 4:4:4 64x64, HBD 4:2:2, monochrome, lossless and the legacy path stay UV_DC_PRED. CFL chroma search runs on the 8-bit 4:2:0 8x8/16x16, the 8-bit 4:4:4 8x8/16x16, the HBD 4:2:0 8x8/16x16 and the HBD 4:4:4 8x8/16x16 lossy leaves; it is not searched on the 8-bit 64x64, 8-bit 4:4:4 64x64, 8-bit 4:2:2, HBD 4:2:2, HBD 64x64 (4:2:0 or 4:4:4) or lossless leaves. The chroma coefficient-bit estimate uses the fixed zero skip/dc-sign contexts (pre-existing), and the full reference-shaped HBD full-RD low-delay P decision, non-reduced tx sets and the ssim/ac_bias/update_skip_ctx arms remain open. The 8-bit 4:2:2 8x8/16x16 CFL gap named here as not searched was fixed forward by P3-8y (the 8-bit 4:2:2 8x8/16x16 leaves now run the mapped CFL search with horizontal-pair luma AC at Q3 and TX_4X8/TX_8X16 DCT_DCT; the 8-bit 4:2:2 64x64 leaves keep UV_DC_PRED and CFL remains unsearched there).

## mapped CFL chroma search on the 8-bit 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8y) (2027-01-02)

P3-8x mapped the independent chroma UV mode search onto the 8-bit 4:2:2 keyframe 8x8/16x16 lossy leaves; every 8-bit 4:2:2 lossy leaf still lacked the CFL candidate that P3-8l/P3-8u added on the 4:2:0 and 4:4:4 leaves. P3-8y maps CFL to 4:2:2: the luma AC input is the horizontal pair average at Q3 (no vertical subsampling), subtractAverage runs over the CW x CH chroma block, the reference alpha search and per-plane full loop use the 4:2:2 plane residual with DCT_DCT TX_8X16 (16x16 leaf, 8x16 chroma) or TX_4X8 (8x8 leaf, 4x8 chroma), and UV_CFL_PRED competes against the independent winner with ties selecting CFL. The 4:2:2 64x64 leaf keeps its UV_DC_PRED fallback; the 4:2:0, 4:4:4, HBD, monochrome, lossless and legacy paths are unchanged.

- `src/l6_pipeline/md_cfl.h` / `src/l6_pipeline/md_cfl.cpp` (+8 / +15): new `mdc::cflLumaSubsampling422Lbd(input, input_stride, output_q3, width, height)`, the mapped 4:2:2 CFL AC input (ss_x = 1, ss_y = 0): for each row, every chroma column takes the average of its two horizontal luma samples at Q3 (`(input[2 * i] + input[2 * i + 1]) << 2`) into `output_q3` at stride `kCflBufLine`; the caller then runs the landed `subtractAverage` over the CW x CH chroma block (round_offset `(CW * CH) >> 1`, `num_pel_log2` = log2(CW * CH)). The pinned reference only carries the 4:2:0 luma subsampling (`intra_prediction.c:421-443`), so this has the same mapped-extension status as the P3-8u 4:4:4 AC input. `src/l6_pipeline/pipeline.cpp` (+246 / -14): `KeyframeChromaChoiceRectT<CW, CH>` gains `cflAlphaIdx` / `cflAlphaSigns`; `chooseKeyframeChroma422<CW, CH, LB>` gains trailing `const std::uint8_t* lumaRecon = nullptr, int lumaStride = 0`. When `lumaRecon != nullptr` the function runs the CFL candidate after the independent search: mapped 4:2:2 AC via `mdc::cflLumaSubsampling422Lbd(lumaRecon, lumaStride, acQ3, CW, CH)` then `mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, LB == 16 ? 7 : 5)`; per-plane full loop `evalCflPlane(comp, alphaQ3, &ev)` = `mdc::cflPredictLbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, 8, CW, CH)` over the `DC_PRED` base `predict(cands[0], dcPred)`, residual against `srcBuf`, `fwdTxfm2d8x16`/`quantizeFp8x16`/`invTxfm2dAdd8x16` with `g.uscan8x16` (LB = 16, TX_8X16) or `fwdTxfm2d4x8`/`quantizeFp4x8`/`invTxfm2dAdd4x8` with `g.uscan4x8` (LB = 8, TX_4X8) at DCT_DCT, reconstruction SSE, and per-plane `txbEstimateCoeffBits` (`kComponentChromaCb` / `kComponentChromaCr`, `txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = 0, fixed zero skip/dc-sign contexts). The alpha search mirrors `md_cfl_rd_pick_alpha`: zero-alpha initialization over both joint signs of the other plane with `me.cflAlphaFacBits`, all 16 magnitudes x 2 signs x 2 planes with `kCflItrTh = 2` early exit, `CFL_JOINT_SIGNS` totals with `modeRd` (`intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]`), and `cflIdxToAlpha` for the chosen joint sign. The final CFL full loop computes `cflDist`/`cflBits` and `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, true, 0, 0)`; UV_CFL_PRED replaces the independent winner when `cflCost <= bestCost` (ties select CFL, `check_best_indepedant_cfl` :3850-3958), storing `uvMode`, `angle = 0`, `txType = DCT_DCT`, the alphas, eobs, coefficients and reconstructed CFL chroma in `predU`/`predV`. Wiring: the 4:2:2 call sites in `encodeKeyframeGridLeaf16` / `encodeKeyframeGridLeaf8` pass `lumaRec, 16` / `lumaRec, 8`; the `writeCflAlphas` call now takes `chroma422Chosen` as the third source of `cflAlphaIdx`/`cflAlphaSigns` (16x16 after the UV mode; 8x8 under `chromaChosen || chroma444Chosen || chroma422Chosen`). The chosen 4:2:2 path already emits `writeBlockCoeffs` with `uv2y(uvMode)` (UV_CFL_PRED folds to DC_PRED) and the choice's tx type, now DCT_DCT for CFL. Emission: the 4:2:2 leaf UV mode/angle symbols already carry `cfl_allowed = 1`; on a CFL win `writeCflAlphas` writes the joint sign and the nonzero magnitude symbols right after the UV mode, `writeUvAngleDelta` writes the CFL angle row, and the chroma coefficients go through the matched `TX_8X16`/`BLOCK_8X16` (16x16 leaf) or `TX_4X8`/`BLOCK_4X8` (8x8 leaf) `writeBlockCoeffs` call with `uv2y(UV_CFL_PRED) = DC_PRED` and `DCT_DCT`. When CFL loses, the 4:2:2 leaf emits the independent winner exactly as at P3-8x. 4:2:0, 4:4:4, HBD, monochrome, lossless, the 4:2:2 64x64 fallback and the legacy path are byte-identical.
- Named deviation / mapping note: the pinned SVT reference only carries the 4:2:0 luma subsampling for CFL (`intra_prediction.c:421-443`) and hardcodes 4:2:0 chroma geometry in its CFL alpha search / independent search (`product_coding_loop.c:3500-3631`, `:7466-7734`), so the 4:2:2 CFL path is the same CFL algorithm mapped to AV1-spec 4:2:2 geometry: horizontal-only luma subsampling at Q3 (`(a + b) << 2`), `subtractAverage` over the CW x CH chroma block, the reference alpha search over the 4:2:2 plane residual, and the leaf's `TX_8X16`/`TX_4X8` DCT_DCT transforms. The 8-bit 4:2:2 64x64 leaf (two TX_32X32 chroma TUs per plane) keeps its UV_DC_PRED fallback and does not search CFL. Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate; HBD 4:2:2 and the full reference-shaped HBD full-RD low-delay P decision remain open.
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+263): new `CflTarget422` struct and `cflTarget422(W, H, px, py, alphaU, alphaV, yOverride = nullptr, cornerDelta = 0, patchW = 1, patchH = 1)` beside `cflTarget444`: a first 4:2:2 walk with a flat-128 chroma base establishes the target leaf's luma reconstruction, the mapped 4:2:2 AC input is the horizontal pair average at Q3 minus the block average over the CW x CH chroma block (CW = lumaB / 2, CH = lumaB), and the target chroma region is the exact CFL prediction `clip(128 + round_pow2_signed(alpha_q3 * ac_q3, 6))`, with an optional top-left patch. Six new pipeline cases: 16x16 leaf CFL with alphas (4, -3) (joint sign 6, index 0x32; exact 8x16 recon match), 16x16 leaf CFL with a zero-sign U plane (0, +4 -> sign 1, index 0x03; U stays 128), 8x8 leaf CFL with alphas (3, 2) (sign 7, index 0x21; exact 4x8 recon match), 16x16 leaf coded residual under CFL (+40 4x4 patch, eobs > 0, DCT_DCT TX_8X16 read-back), flat 4:2:2 chroma with luma AC keeping the independent UV_DC_PRED winner, and a 4:2:2 64x64 leaf CFL control (`uvModes` != UV_CFL_PRED, `cflSigns`/`cflIdx` -1). `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (+39): one primitive case `P3-8y mapped cfl_luma_subsampling_422: horizontal pair average at Q3` checking the 8x16 (16x16 luma leaf) and 4x8 (8x8 luma leaf) outputs plus the untouched samples outside the written region. No existing P3-8i..P3-8x test was changed.
- RED: first a compile-failure RED on the old tree (`red_p3_8y_step1_build.log`): the new primitive test fails with `error C2039: 'cflLumaSubsampling422Lbd': is not a member of 'pipeline::mdc'` / `error C3861` at `test_p3_4_full_loop.cpp(1219)` and `(1234)`. After adding only the primitive (`green_p3_8y_primitive.log`: 1 case, 6 assertions passed), the behavioural RED on the unmodified P3-8x pipeline + final test file (`red_p3_8y_l6.log`): 7 cases, 3 passed / 4 failed, 1,537 assertions, 94 failed. The 3 passes are the primitive test, the flat 4:2:2 16x16 control and the 4:2:2 64x64 control; the four CFL cases fail on the old code (old 4:2:2 leaves emitted the independent winner UV_DC_PRED with no CFL): 16x16 CFL 26 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobsU`/`eobsV` 5/5 vs 0/0, 21 reconU sample mismatches), 16x16 zero-sign U 25 (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 0x03, `eobsV` 5 vs 0, 21 reconV sample mismatches; U flat 128 matched), 8x8 CFL 40 (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21, `eobsU`/`eobsV` 5/5 vs 0/0, 26 reconU + 9 reconV sample mismatches), 16x16 coded residual 3 (`uvModes` 0 vs 13, `cflSigns`/`cflIdx` -1 vs >= 0).
- GREEN (`green_p3_8y_l6.log`, P3-8y focus: 7 cases / 1,537 assertions). Full l6 (`green_p3_8y_l6_full.log`): 742/742 cases, 1,526,125 assertions (was 735/735, 1,524,588 at P3-8x), 50.4 s. Other suites (`suites_after_p3_8y.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 378/378 (292,340), av1_cli_tests 79/79 (926,841).
- `probe_p3_8y.py` 89 cases plus 12 determinism re-checks, `cases=89 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8x CLI `av1_gpu_cli_p3_8x.exe`, new = P3-8y CLI `av1_gpu_cli_p3_8y.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 31 changed streams = all 27 8-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (grid80x80 4,901 -> 4,901 B, grid96x80 5,659 -> 5,657 B, grid72x80 4,498 -> 4,500 B, grid88x80 5,149 -> 5,151 B, grid80x96 5,729 -> 5,728 B, grid96x96 6,581 -> 6,575 B, grid88x72 4,574 -> 4,580 B, grid72x88 4,709 -> 4,708 B, grid96x72 5,018 -> 5,021 B, grid88x88 5,359 -> 5,359 B, grid104x88 7,343 -> 7,345 B, grid72x72 4,085 -> 4,089 B, grid104x72 6,454 -> 6,456 B, grid72x104 7,148 -> 7,147 B, grid128x96 9,283 -> 9,280 B, grid80x72 4,346 -> 4,348 B, grid96x88 5,900 -> 5,900 B, grid88x96 6,004 -> 5,991 B, grid72x96 5,217 -> 5,217 B, grid104x80 7,102 -> 7,102 B, grid80x88 5,111 -> 5,113 B, grid88x104 8,017 -> 8,014 B, grid72x112 7,413 -> 7,415 B, grid112x72 6,805 -> 6,807 B, grid80x104 7,679 -> 7,689 B, grid112x80 7,451 -> 7,451 B, grid80x112 8,120 -> 8,124 B) plus 4 explicit mapped 4:2:2 CFL targets whose target leaf chroma is the exact CFL prediction built from the leaf's luma reconstruction (cfl422_16 733 -> 727 B, cfl422_16_zeroU 730 -> 727 B, cfl422_16_coded 764 -> 762 B with a +40 top-left 4x4 patch, cfl422_8 541 -> 537 B; every CFL target recon changed, luma SSE unchanged: 832,642 for the 16x16 targets and 824,795 for the 8x8 target); 58 controls byte-identical: the 7 P3-8x explicit 8-bit 4:2:2 independent-predictor targets (target422_16_V/H/PAETH 3,379 B, target422_8_V/H 2,549 B, target422_16_V_coded 3,470 B, target422_8_V_coded 2,576 B; the independent exact copy still beats CFL), 12 8-bit 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 64x128, 128x64, 192x128, 128x192, 192x192, 104x104, 104x64, 64x104, 104x128 and 128x104), 8-bit 4:2:0/4:4:4/monochrome grids (6 at 80x80/72x72 plus 4 more 4:2:0 shapes 128x128/72x88/96x80/80x96 and 3 more 4:4:4 shapes 96x80/88x72/128x96), 10 HBD 4:2:2 grids (five 10-bit and five 12-bit), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 6 lossless streams (8-bit 4:2:2/4:4:4/4:2:0, 10-bit 4:4:4/4:2:2, 12-bit 4:2:0). Determinism bytes: grid80x80_C422 4,901; grid72x72_C422 4,089; grid128x96_C422 9,280; target422_16_V 3,379; target422_8_V 2,549; target422_16_V_coded 3,470; cfl422_16 727; cfl422_16_coded 762; cfl422_8 537; ctrl_grid128x128_C422 13,756; ctrl_grid80x80_C420 3,118; ctrl_grid80x80_C444p10 9,018. No committed artifact changed.
- Gates: Release CTest 25/25 in 328.04 s (`ctest_release_p3_8y.log`); Debug ASan CTest 25/25 in 2165.67 s (`ctest_asan_p3_8y.log`; pre-existing `golden_gen` link/compile errors `golden_a3w` `IMPLIES` in `asan_build_p3_8y.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8y.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8y.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8y.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8y.log`; doc unchanged); proof part 3 936 cases / 575.5 s (`size3_run_p3_8y.log`; per-run logs `size3_*_p3_8y.log`), part 4 1,392 cases / 870.7 s (`size4_run_p3_8y.log`; per-run logs `size4_*_p3_8y.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8y.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8y.log`).

Limits at P3-8y: independent chroma UV mode search runs on the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, 8-bit 4:2:2 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64 and HBD 4:4:4 8x8/16x16 lossy leaves; the 8-bit 4:2:2 64x64 leaves, 8-bit 4:4:4 64x64, HBD 4:4:4 64x64, HBD 4:2:2, monochrome, lossless and the legacy path stay UV_DC_PRED. CFL chroma search runs on the 8-bit 4:2:0 8x8/16x16, the 8-bit 4:4:4 8x8/16x16, the 8-bit 4:2:2 8x8/16x16, the HBD 4:2:0 8x8/16x16 and the HBD 4:4:4 8x8/16x16 lossy leaves; it is not searched on the 8-bit 64x64, 8-bit 4:4:4 64x64, 8-bit 4:2:2 64x64, HBD 4:2:2, HBD 64x64 (4:2:0 or 4:4:4) or lossless leaves. The 4:2:2 CFL AC input is a mapped extension (horizontal luma pair average at Q3; the reference only carries 4:2:0 subsampling). The chroma coefficient-bit estimate uses the fixed zero skip/dc-sign contexts (pre-existing), and the full reference-shaped HBD full-RD low-delay P decision, non-reduced tx sets and the ssim/ac_bias/update_skip_ctx arms remain open. The HBD 4:2:2 8x8/16x16 independent-search gap named here was fixed forward by P3-8z (the HBD 4:2:2 8x8/16x16 leaves now run the mapped independent chroma UV mode search with TX_4X8/TX_8X16 and the verbatim reference HIGHBD_VAR(8, 16)/HIGHBD_VAR(4, 8) variance; the HBD 4:2:2 64x64 leaves keep UV_DC_PRED and CFL remains unsearched on the HBD 4:2:2 leaves).

## mapped independent chroma UV mode search on the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8z) (2027-01-02)

P3-8y mapped the CFL candidate onto the 8-bit 4:2:2 keyframe 8x8/16x16 lossy leaves, but every HBD (10/12-bit) 4:2:2 lossy leaf still emitted fixed UV_DC_PRED (one TX_8X16 / TX_4X8 DCT_DCT TU per plane, 64x64 leaves two TX_32X32 TUs). P3-8z maps the 61-candidate independent chroma search to HBD 4:2:2 geometry: a 16x16 luma leaf has an 8x16 chroma block at half-width/full-height coordinates (BLOCK_8X16, TX_8X16, 128 coefficients) and an 8x8 leaf has a 4x8 chroma block (BLOCK_4X8, TX_4X8, 32 coefficients), with the mapped luma 8x8/16x16 availability, the two verbatim reference HBD variance instances HIGHBD_VAR(8, 16) / HIGHBD_VAR(4, 8), the reference stable sort and 16+DC full loop, HBD forward/quantize/inverse at the matched tx size, the UV-derived tx type, chroma reconstruction SSE and coefficient bits, and the UV fast rate at the mapped luma row. The HBD 4:2:2 64x64 leaf keeps its UV_DC_PRED fallback; CFL is not searched on HBD 4:2:2 yet; every 8-bit stream, HBD 4:2:0/4:4:4/monochrome, lossless and the legacy path are unchanged.

- `src/l9_analysis/temporal_filter.h` / `src/l9_analysis/temporal_filter.cpp` (+10 / +25): two verbatim reference `HIGHBD_VAR` instances, `highbd10Var8x16` (`HIGHBD_VAR(8, 16)`, `svt_psnr.c:176`) and `highbd10Var4x8` (`HIGHBD_VAR(4, 8)`, `svt_psnr.c:179`) - the `fn_ptr->vf_hbd_10` targets for the 8x16 / 4x8 chroma blocks of the HBD 4:2:2 16x16 / 8x8 luma leaves (`BLOCK_8X16` / `BLOCK_4X8`). Both reuse the landed `highbd10VarCore` accumulation and `ROUND_POWER_OF_TWO` dispatch shifts (`*sse = (sseLong + 8) >> 4`, `sum = (sumLong + 2) >> 2`, `var = sse - sum * sum / (W * H)` clamped at 0). `src/l6_pipeline/pipeline.cpp` (+368 / -8): new `KeyframeChromaChoiceRectHb<CW, CH>` struct carrying `uvMode`, `angle`, `txType`, `eobU`/`eobV`, `qcU`/`dqU`/`qcV`/`dqV` and `predU`/`predV` (`CW * CH` entries: 128 for the 16x16 leaf's 8x16 chroma, 32 for the 8x8 leaf's 4x8 block). New `chooseKeyframeChroma422Hb<CW, CH, LB>(me, lambda, qt, scan, srcU, srcV, reconU, reconV, cw, ch, width, height, px, py, lumaRow, bd, aboveUv, leftUv, out)` after `chooseKeyframeChroma420Hb`: chroma at half-width/full-height coordinates (`uvX = px / 2`, `uvY = py`), `CW`/`CH` = 8/16 at `LB = 16` and 4/8 at `LB = 8`; mapped luma 8x8/16x16 availability via `keyframeGridTopRightPx`/`keyframeGridBottomLeftPx(px, py, LB, 0, 0, width, height)` clamped to `cw`/`ch`; neighbour UV modes passed from `uvModeAbove[(px / 2) / 4]`/`uvModeLeft[py / 4]` through `intra::uv2y`. Candidate set and search mirror the 4:2:0 HBD search: 61 candidates (13 UV modes, 7 angle deltas for the eight directional modes), fast loop `analysis::temporal::highbd10Var8x16` (LB = 16) or `highbd10Var4x8` (LB = 8) summed over Cb and Cr plus the reference stable selection sort, a 16-candidate full loop with `UV_DC_PRED` always tested, `intra::buildIntraPredictorsHigh` at `CW x CH`, `l16_rdo::getIntraUvTxType(uv, txSizeInt, 1)`, `highbdFwdTxfmHb`/`quantizeFpHb` with `scan8x16` / `scan4x8` and `invTxfm2dAddHb8x16` (TX_8X16) or `invTxfm2dAddHb` with `TxSize::TX_4X8` (TX_4X8), `txbEstimateCoeffBits` (`txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = UV-derived tx type, `kComponentChroma`), `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, false, 0, 0)` and `RDCOST(lambda, tout.cb + tout.cr + uvRate, sse << 4)` with strict `<`. Wiring: the HBD 16x16 and 8x8 lossy leaf lambdas run the mapped search after the 4:4:4 block and before the 4:2:0 block when `!monochrome && chroma422 && txtTables`, with `lumaRow` = `fimodeToIntraMode[choice.filterIntra]` for filter-intra and `choice.mode` otherwise; the chosen UV mode and angle feed `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (the condition gains `chroma422Chosen`). The chosen 4:2:2 path updates `uvModeAbove`/`uvModeLeft` (2x4 chroma mi for 8x16, 1x2 for 4x8), emits `writeBlockCoeffs(..., scan8x16, TX_8X16, BLOCK_8X16, ...)` or `(..., scan4x8, TX_4X8, BLOCK_4X8, ...)` with `COMPONENT_CHROMA`, `uv2y(uvMode)` and the choice's tx type, reconstructs the 8x16/4x8 chroma from `predU`/`predV`, and returns; the old HBD 4:2:2 DC fallback remains the `else` path. The HBD 4:2:2 64x64 leaf (two TX_32X32 TUs per plane) keeps its `UV_DC_PRED` fallback; CFL is not searched on HBD 4:2:2. Emission: HBD 4:2:2 leaf UV mode/angle use the existing `writeUvMode` (`cfl_allowed = 1`) and `writeUvAngleDelta` (BLOCK_16X16 / BLOCK_8X8); chroma coefficients use the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` `writeBlockCoeffs` path and the UV-derived tx type, and reconstruction comes from the search `predU`/`predV`. The HBD 4:2:2 64x64 fallback, the HBD 4:2:0/4:4:4/monochrome leaves, every 8-bit stream, lossless and the legacy path are byte-identical.
- Named deviation / mapping note: the pinned SVT reference hardcodes 4:2:0 chroma subsampling (ss_x = ss_y = 1, `enc_intra_prediction.c:442-443`) and 4:2:0 chroma geometry in `search_best_independent_uv_mode` (`product_coding_loop.c:7466-7734`), so this is the same independent chroma algorithm mapped to AV1-spec 4:2:2 geometry (ss_x = 1, ss_y = 0), not a verbatim SVT 4:2:2 path; the two highbd_10 variance instances it consumes (`HIGHBD_VAR(8, 16)`, `HIGHBD_VAR(4, 8)`) are verbatim reference instances. The HBD 4:2:2 64x64 leaf keeps its `UV_DC_PRED` TX_32X32 fallback, and CFL remains unsearched on the HBD 4:2:2 leaves. Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate.
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+433 / -9): `runTxt` gains a trailing `chroma422` flag after `chroma444` and the 4:2:2 chroma height `H`; `readHbdChromaTile` gains a `chroma422` mode that reads the 4:2:2 chroma layout: a 64x64 leaf as two `TX_32X32`/`BLOCK_32X64` TUs per plane stacked vertically, a 16x16 leaf as one `TX_8X16`/`BLOCK_8X16` TU per plane and an 8x8 leaf as one `TX_4X8`/`BLOCK_4X8` TU per plane, at half-width/full-height coordinates with `uv2y(uvMode)` and the default rectangular scans. New `fillChroma422Hbd` and `HbdChromaTarget422` / `hbdChromaTarget422(W, H, px, py, uvMode, angle, cornerDelta, bd, expectedLeaves, uBase, vBase, patchW, patchH)` builder: a first 4:2:2 walk establishes the reconstructed 4:2:2 chroma edges and neighbour UV modes (mapped luma 8x8/16x16 availability tables and frame-edge clamps); the target 8x16 / 4x8 chroma block is the exact independent predictor of those edges. Nine new cases: 10-bit 16x16 leaf UV_V_PRED vertical copy (exact 8x16 recon match), 16x16 UV_H_PRED horizontal copy, 16x16 UV_PAETH_PRED copy, 16x16 UV_V_PRED angle delta +3, 16x16 coded residual under UV_V_PRED with a +192 2x2 corner patch (eobsU/eobsV > 0, TX_8X16), 10-bit 8x8 leaf UV_V_PRED vertical copy (exact 4x8 recon match), 12-bit 16x16 leaf UV_V_PRED vertical copy, flat 4:2:2 chroma keeping UV_DC_PRED, and a 4:2:2 64x64 leaf control keeping UV_DC_PRED. `src/l9_analysis/tests/test_temporal.cpp` (+91): new case `l9 temporal highbd10Var8x16 and highbd10Var4x8 instances` with an independent oracle, poison-carrier windows, zero-residual and constant-offset checks (sse 200 for 128 samples x 25 and 50 for 32 samples x 25) for both new variance instances. No existing P3-8i..P3-8y test was changed.
- RED: first a compile-failure RED for the l9 primitives (`red_p3_8z_l9_step1_build.log`): `error C2039: 'highbd10Var8x16': is not a member of 'analysis::temporal'` and `'highbd10Var4x8'` plus `error C3861` at `test_temporal.cpp(2320)`, `(2321)`, `(2353)`, `(2360)`, `(2367)`; after adding the l9 primitives (`green_p3_8z_l9_primitive.log`: 1 case, 16 assertions passed), the behavioural RED on the unmodified P3-8y pipeline + final l6 test file (`red_p3_8z_l6.log`): 9 cases, 2 passed / 7 failed, 871 assertions, 22 failed. The 2 passes are the flat 4:2:2 HBD control and the 4:2:2 64x64 control; the seven searched families fail on the old code (old HBD 4:2:2 leaves emitted UV_DC_PRED with TX_8X16/TX_4X8 DC residuals): 10-bit 16x16 V (`uvModes` 0 vs 1, `eobsU`/`eobsV` 29/29 vs 0/0, 256 recon sample mismatches), 16x16 H (`uvModes` 0 vs 2, `eobsU`/`eobsV` 1/1 vs 0/0), 16x16 PAETH (`uvModes` 0 vs 12, `eobs` 7/7 vs 0/0), 16x16 angle delta (`uvModes` 0 vs 1, `uvAngles` 0 vs 3, `eobs` 38/38 vs 0/0), 16x16 coded residual (`uvModes` 0 vs != 0), 10-bit 8x8 V (`uvModes` 0 vs 1, `eobs` 7/7 vs 0/0, 64 recon sample mismatches), 12-bit 16x16 V (`uvModes` 0 vs 1, `eobs` 29/29 vs 0/0).
- GREEN (`green_p3_8z_l6.log`, P3-8z focus: 9 cases / 871 assertions; `green_p3_8z_l9_primitive.log`: 1 case / 16 assertions). Full l6 (`green_p3_8z_l6_full.log`): 751/751 cases, 1,526,996 assertions (was 742/742, 1,526,125 at P3-8y), 50.6 s. Full l9 (`green_p3_8z_l9_full.log`): 379/379 cases, 292,356 assertions (was 378/378, 292,340). Other suites (`suites_after_p3_8z.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), av1_cli_tests 79/79 (926,841).
- `probe_p3_8z.py` 81 cases plus 11 determinism re-checks, `cases=81 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8y CLI `av1_gpu_cli_p3_8y.exe`, new = P3-8z CLI `av1_gpu_cli_p3_8z.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 45 changed streams = all 27 10-bit 4:2:2 lossy grid streams with at least one 8x8/16x16 leaf (sizes old -> new: grid80x80 5,034 -> 4,955 B, grid96x80 5,899 -> 5,723 B, grid72x80 4,620 -> 4,542 B, grid88x80 5,354 -> 5,197 B, grid80x96 5,914 -> 5,783 B, grid96x96 6,858 -> 6,636 B, grid88x72 4,747 -> 4,617 B, grid72x88 4,844 -> 4,739 B, grid96x72 5,254 -> 5,075 B, grid88x88 5,578 -> 5,388 B, grid104x88 7,583 -> 7,408 B, grid72x72 4,173 -> 4,123 B, grid104x72 6,608 -> 6,511 B, grid72x104 7,241 -> 7,218 B, grid128x96 9,576 -> 9,361 B, grid80x72 4,480 -> 4,395 B, grid96x88 6,185 -> 5,953 B, grid88x96 6,253 -> 6,044 B, grid72x96 5,375 -> 5,254 B, grid104x80 7,305 -> 7,171 B, grid80x88 5,288 -> 5,155 B, grid88x104 8,235 -> 8,105 B, grid72x112 7,506 -> 7,484 B, grid112x72 6,973 -> 6,879 B, grid80x104 7,826 -> 7,765 B, grid112x80 7,655 -> 7,523 B, grid80x112 8,261 -> 8,209 B) plus all 10 12-bit 4:2:2 grid streams (grid80x80 5,105 -> 5,060 B, grid72x72 4,270 -> 4,250 B, grid128x96 9,706 -> 9,587 B, grid96x80 5,965 -> 5,860 B, grid88x72 4,819 -> 4,761 B, grid80x96 5,998 -> 5,907 B, grid72x88 4,954 -> 4,900 B, grid96x96 6,949 -> 6,809 B, grid104x88 7,646 -> 7,544 B, grid80x112 8,287 -> 8,262 B) plus 8 explicit HBD 4:2:2 chroma targets whose target leaf chroma is the exact independent predictor of its reconstructed edges (10-bit: t422b10_16_V 1,902 -> 1,844 B, t422b10_16_H 1,899 -> 1,844 B, t422b10_16_PAETH 1,904 -> 1,844 B, t422b10_8_V 1,440 -> 1,400 B, t422b10_16_V_coded 1,934 -> 1,880 B and t422b10_8_V_coded 1,451 -> 1,415 B with a +160 10-bit top-left patch; 12-bit: t422b12_16_V 1,927 -> 1,904 B, t422b12_8_V 1,490 -> 1,478 B; every target recon changed, luma SSE unchanged: 13,383,979 for the 10-bit 16x16 targets, 13,252,573 for the 10-bit 8x8 target, 214,994,666 for t422b12_16_V and 212,667,513 for t422b12_8_V); 36 controls byte-identical: 16 8-bit streams (grid80x80/72x72/128x96/88x96 4:2:2, 80x80/72x72/128x96 4:2:0, 80x80/72x72/88x96 4:4:4, 80x80/72x72 monochrome and 5 lossless streams), 8 HBD 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 192x128 and 104x104 at 10-bit and 12-bit: the HBD 4:2:2 64x64 leaf keeps UV_DC_PRED and two TX_32X32 TUs per plane) and 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72). Determinism bytes: grid80x80_C422p10 4,955; grid72x72_C422p10 4,123; grid128x96_C422p12 9,587; t422b10_16_V 1,844; t422b10_8_V 1,400; t422b10_16_V_coded 1,880; t422b12_16_V 1,904; ctrl_grid128x128_C422p10 13,853; ctrl_grid80x80_C422 4,901; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444p10 9,018. No committed artifact changed.
- Gates: Release CTest 25/25 in 321.37 s (`ctest_release_p3_8z.log`); Debug ASan CTest 25/25 in 2221.77 s (`ctest_asan_p3_8z.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_8z.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8z.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8z.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8z.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8z.log`; doc unchanged); proof part 3 936 cases / 568.5 s (`size3_run_p3_8z.log`; per-run logs `size3_*_p3_8z.log`), part 4 1,392 cases / 854.2 s (`size4_run_p3_8z.log`; per-run logs `size4_*_p3_8z.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8z.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8z.log`).

Limits at P3-8z: independent chroma UV mode search runs on the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, 8-bit 4:2:2 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64, HBD 4:4:4 8x8/16x16 and HBD 4:2:2 8x8/16x16 lossy leaves; the 8-bit 4:2:2 64x64 leaves, 8-bit 4:4:4 64x64, HBD 4:4:4 64x64, HBD 4:2:2 64x64, monochrome, lossless and the legacy path stay UV_DC_PRED. CFL chroma search runs on the 8-bit 4:2:0 8x8/16x16, the 8-bit 4:4:4 8x8/16x16, the 8-bit 4:2:2 8x8/16x16, the HBD 4:2:0 8x8/16x16 and the HBD 4:4:4 8x8/16x16 lossy leaves; it is not searched on the HBD 4:2:2 leaves, the 64x64 leaves (cfl_allowed = 0) or lossless leaves. The 4:2:2 independent search and its HBD twin are mapped extensions of the reference 4:2:0 geometry; the HBD 8x16 / 4x8 variance instances are verbatim reference HIGHBD_VAR instances. The chroma coefficient-bit estimate uses the fixed zero skip/dc-sign contexts (pre-existing), and the full reference-shaped HBD full-RD low-delay P decision, non-reduced tx sets and the ssim/ac_bias/update_skip_ctx arms remain open. The HBD 4:2:2 8x8/16x16 CFL gap named here as not searched was fixed forward by P3-8aa (the HBD 4:2:2 8x8/16x16 leaves now run the mapped CFL search with horizontal-pair uint16 luma AC at Q3 and TX_4X8/TX_8X16 DCT_DCT; CFL is not allowed at 64x64, so the HBD 4:2:2 64x64 leaves keep UV_DC_PRED).

## mapped CFL chroma search on the HBD (10/12-bit) 4:2:2 keyframe 8x8 and 16x16 lossy leaves (P3-8aa) (2027-01-02)

P3-8z mapped the independent chroma UV mode search onto the HBD (10/12-bit) 4:2:2 keyframe 8x8/16x16 lossy leaves; every HBD 4:2:2 lossy leaf still lacked the CFL candidate that P3-8l/P3-8u/P3-8y and P3-8v/P3-8w added on the other leaves. P3-8aa maps CFL to HBD 4:2:2: the luma AC input is the horizontal uint16 pair average at Q3 (no vertical subsampling), subtractAverage runs over the CW x CH chroma block, the reference alpha search and per-plane full loop use the 4:2:2 plane residual with HBD DCT_DCT TX_8X16 (16x16 leaf, 8x16 chroma) or TX_4X8 (8x8 leaf, 4x8 chroma), and UV_CFL_PRED competes against the independent winner with ties selecting CFL. The HBD 4:2:2 64x64 leaf keeps its UV_DC_PRED fallback; every 8-bit stream, HBD 4:2:0/4:4:4/monochrome, lossless and the legacy path are unchanged.

- `src/l6_pipeline/md_cfl.h` / `src/l6_pipeline/md_cfl.cpp` (+7 / +19): new `mdc::cflLumaSubsampling422Hbd(input, input_stride, output_q3, width, height)`, the HBD twin of the mapped 4:2:2 CFL AC input: each chroma sample is the average of its two horizontal uint16 luma samples at Q3 (`(a + b) << 2`; 12-bit ceiling 4095 + 4095 = 8190, << 2 = 32760 fits int16) at stride `kCflBufLine`; the caller then runs `subtractAverage` over the CW x CH chroma block. Same mapped-extension status as the LBD 4:2:2 and the 4:4:4 AC inputs (the pinned reference only carries 4:2:0 subsampling, `intra_prediction.c:437-445`). `src/l6_pipeline/pipeline.cpp` (+245 / -14): `KeyframeChromaChoiceRectHb<CW, CH>` gains `cflAlphaIdx` / `cflAlphaSigns`; `chooseKeyframeChroma422Hb<CW, CH, LB>` gains trailing `const std::uint16_t* lumaRecon = nullptr, int lumaStride = 0`. When `lumaRecon != nullptr` the function runs the CFL candidate after the independent search: mapped 4:2:2 HBD AC via `mdc::cflLumaSubsampling422Hbd(lumaRecon, lumaStride, acQ3, CW, CH)` then `mdc::subtractAverage(acQ3, CW, CH, (CW * CH) >> 1, LB == 16 ? 7 : 5)`; per-plane full loop `evalCflPlane(comp, alphaQ3, &ev)` = `mdc::cflPredictHbd(acQ3, dcPred[comp], CW, cflPred, CW, alphaQ3, bd, CW, CH)` over the `DC_PRED` base `predict(cands[0], dcPred)`, residual against `srcBuf`, HBD transform `highbdFwdTxfmHb` (`TxfmParamHb`, `TX_8X16`/`TX_4X8`, `bd`, `isHbd = 1`) + `quantizeFpHb` with `scan8x16`/`scan4x8` + `invTxfm2dAddHb8x16` (TX_8X16) or `invTxfm2dAddHb` (TX_4X8) at DCT_DCT, reconstruction SSE, and per-plane `txbEstimateCoeffBits` (`kComponentChromaCb`/`kComponentChromaCr`, `txSize = txSizeUv` = TX_8X16/TX_4X8, `txTypeUv` = 0, fixed zero skip/dc-sign contexts). The alpha search mirrors `md_cfl_rd_pick_alpha`: zero-alpha initialization over both joint signs of the other plane with `me.cflAlphaFacBits`, all 16 magnitudes x 2 signs x 2 planes with `kCflItrTh = 2` early exit, `CFL_JOINT_SIGNS` totals with `modeRd` (`intraUvModeFacBits[1][lumaRow][UV_CFL_PRED]`), `cflIdxToAlpha` for the chosen joint sign. The final CFL full loop computes `cflDist`/`cflBits` and `getIntraUvFastRate(&me, f, BLOCK_16X16/BLOCK_8X8, LB, LB, px, py, true, 0, 0)`; UV_CFL_PRED replaces the independent winner when `cflCost <= bestCost` (ties select CFL), storing `uvMode`, `angle = 0`, `txType = DCT_DCT`, the alphas, eobs, coefficients and reconstructed CFL chroma in `predU`/`predV`. Wiring: the HBD 4:2:2 call sites pass `lumaRec, 16` / `lumaRec, 8`; the inherited `writeCflAlphas` call gains `chroma422Chosen` as the third source of `cflAlphaIdx`/`cflAlphaSigns` in both HBD writers. The chosen 4:2:2 path already emits `writeBlockCoeffs` with `uv2y(uvMode)` (UV_CFL_PRED folds to DC_PRED) and the choice's tx type, now DCT_DCT for CFL. Emission: on a CFL win `writeCflAlphas` writes the joint sign and nonzero magnitude symbols right after the UV mode, `writeUvAngleDelta` writes the CFL angle row, and the chroma coefficients go through the matched `TX_8X16`/`BLOCK_8X16` or `TX_4X8`/`BLOCK_4X8` `writeBlockCoeffs` path with `uv2y(UV_CFL_PRED) = DC_PRED` and `DCT_DCT`. When CFL loses, the HBD 4:2:2 leaf emits the independent winner exactly as at P3-8z. The HBD 4:2:2 64x64 fallback, HBD 4:2:0/4:4:4/monochrome, every 8-bit stream, lossless and the legacy path are byte-identical.
- Named deviation / mapping note: the pinned SVT reference only carries the 4:2:0 HBD luma subsampling for CFL (`intra_prediction.c:437-445`) and 4:2:0 chroma geometry in its CFL alpha search (`product_coding_loop.c:3500-3631`), so the HBD 4:2:2 CFL path is the same CFL algorithm mapped to AV1-spec 4:2:2 geometry: horizontal-only uint16 luma subsampling at Q3 (`(a + b) << 2`), `subtractAverage` over the CW x CH chroma block, the reference alpha search over the 4:2:2 plane residual, and the leaf's `TX_8X16`/`TX_4X8` DCT_DCT transforms. The HBD 4:2:2 64x64 leaf keeps its `UV_DC_PRED` fallback; CFL is not allowed at 64x64 (`rd_cost.c:483`). Pre-existing model limits carry over: fixed zero skip/dc-sign contexts in the chroma coefficient-bit estimate; the full reference-shaped HBD full-RD low-delay P decision remains open.
- `src/l6_pipeline/tests/test_p4_10_hbd.cpp` (+288): new `CflTarget422Hbd` struct and `cflTarget422Hbd(W, H, px, py, alphaU, alphaV, bd, cornerDelta = 0, patchW = 1, patchH = 1)` builder: a first 4:2:2 walk with flat mid-grey chroma (`1 << (bd - 1)`) and `hbdLumaTileBump` establishes the target leaf's luma reconstruction; the mapped 4:2:2 AC input is the horizontal uint16 pair average at Q3 minus the block average over the CW x CH chroma block (CW = lumaB / 2, CH = lumaB), and the target chroma region is the exact HBD CFL prediction `clip(mid + round_pow2_signed(alpha_q3 * ac_q3, 6))`, with an optional 10-bit-unit scaled corner patch. Seven new pipeline cases: 10-bit 16x16 leaf CFL with alphas (4, -3) (joint sign 6, index 0x32; exact 8x16 recon match), 16x16 leaf CFL with a zero-sign U plane (0, +4 -> sign 1, index 0x03; U stays mid), 10-bit 8x8 leaf CFL with alphas (3, 2) (sign 7, index 0x21; exact 4x8 recon match), 16x16 leaf coded residual under CFL (+40 4x4 patch; eobsU/eobsV > 0; DCT_DCT TX_8X16 read-back), flat 4:2:2 chroma with luma AC keeping the independent UV_DC_PRED winner, 12-bit 16x16 leaf CFL with alphas (4, -3) (sign 6, index 0x32; exact recon match), and a 4:2:2 64x64 leaf control never selecting CFL (`cflSigns`/`cflIdx` -1). `src/l6_pipeline/tests/test_p3_4_full_loop.cpp` (+53): one primitive case `P3-8aa mapped cfl_luma_subsampling_422_hbd: horizontal pair average at Q3` covering the 8x16 and 4x8 outputs, the 12-bit ceiling pair (4095 + 4095 -> 32760) and untouched samples outside the written region. No existing P3-8i..P3-8z test was changed.
- RED: first a compile-failure RED (`red_p3_8aa_step1_build.log`): `error C2039: 'cflLumaSubsampling422Hbd': is not a member of 'pipeline::mdc'` / `error C3861` at `test_p3_4_full_loop.cpp(1259)`, `(1275)`, `(1285)`; after adding only the primitive (`green_p3_8aa_primitive.log`: 1 case, 7 assertions passed), the behavioural RED on the unmodified P3-8z pipeline + final l6 test file (`red_p3_8aa_l6.log`): 8 cases, 3 passed / 5 failed, 1,239 assertions, 578 failed. The 3 passes are the primitive test, the flat 4:2:2 HBD control and the 4:2:2 64x64 control; the five CFL cases fail on the old code (old HBD 4:2:2 leaves emitted the independent winner with no CFL): 10-bit 16x16 CFL 189 failed checks (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobsU`/`eobsV` nonzero vs 0/0, 90 recU + 94 recV mismatches), 16x16 zero-sign U 94 (`uvModes` 0 vs 13, `cflSigns` -1 vs 1, `cflIdx` -1 vs 0x03, `eobsV` nonzero vs 0, 90 recV mismatches; U mid matched), 8x8 CFL 49 (`uvModes` 0 vs 13, `cflSigns` -1 vs 7, `cflIdx` -1 vs 0x21, `eobsU`/`eobsV` nonzero vs 0/0, 28 recU + 16 recV mismatches), 16x16 coded residual 3 (`uvModes` 0 vs 13, `cflSigns`/`cflIdx` -1 vs >= 0), 12-bit 16x16 CFL 243 (`uvModes` 0 vs 13, `cflSigns` -1 vs 6, `cflIdx` -1 vs 0x32, `eobs` nonzero vs 0/0, 124 recU + 114 recV mismatches).
- GREEN (`green_p3_8aa_l6.log`, P3-8aa focus: 8 cases / 1,239 assertions; `green_p3_8aa_primitive.log`: 1 case / 7 assertions). Full l6 (`green_p3_8aa_l6_full.log`): 759/759 cases, 1,528,235 assertions (was 751/751, 1,526,996 at P3-8z), 53.6 s. Other suites (`suites_after_p3_8aa.log`): l7 156/156 (109,012), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (926,841).
- `probe_p3_8aa.py` 80 cases plus 12 determinism re-checks, `cases=80 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8z CLI `av1_gpu_cli_p3_8z.exe`, new = P3-8aa CLI `av1_gpu_cli_p3_8aa.exe`; both libdav1d and libaom-av1 decode == recon on every old and new case; old_ok=new_ok=True and last-frame luma SSE identical old vs new on every row): 49 changed streams = 26 of the 27 10-bit 4:2:2 grid streams (grid128x96 unchanged 9,361 B; grid80x80 4,955 -> 4,954 B, grid96x80 5,723 -> 5,727 B, grid72x80 4,542 -> 4,538 B, grid88x80 5,197 -> 5,197 B, grid80x96 5,783 -> 5,782 B, grid96x96 6,636 -> 6,636 B, grid88x72 4,617 -> 4,621 B, grid72x88 4,739 -> 4,737 B, grid96x72 5,075 -> 5,084 B, grid88x88 5,388 -> 5,388 B, grid104x88 7,408 -> 7,408 B, grid72x72 4,123 -> 4,124 B, grid104x72 6,511 -> 6,513 B, grid72x104 7,218 -> 7,219 B, grid80x72 4,395 -> 4,396 B, grid96x88 5,953 -> 5,956 B, grid88x96 6,044 -> 6,047 B, grid72x96 5,254 -> 5,251 B, grid104x80 7,171 -> 7,170 B, grid80x88 5,155 -> 5,152 B, grid88x104 8,105 -> 8,107 B, grid72x112 7,484 -> 7,487 B, grid112x72 6,879 -> 6,881 B, grid80x104 7,765 -> 7,765 B, grid112x80 7,523 -> 7,522 B, grid80x112 8,209 -> 8,205 B), all 10 12-bit 4:2:2 grid streams (grid80x80 5,060 -> 5,074 B, grid72x72 4,250 -> 4,270 B, grid128x96 9,587 -> 9,619 B, grid96x80 5,860 -> 5,911 B, grid88x72 4,761 -> 4,807 B, grid80x96 5,907 -> 5,933 B, grid72x88 4,900 -> 4,915 B, grid96x96 6,809 -> 6,872 B, grid104x88 7,544 -> 7,570 B, grid80x112 8,262 -> 8,276 B) plus 7 explicit HBD 4:2:2 CFL targets whose target leaf chroma is the exact HBD CFL prediction built from the leaf's luma reconstruction (10-bit: cfl422b10_16 613 -> 607 B, cfl422b10_16_zeroU 610 -> 607 B, cfl422b10_16_coded 614 -> 612 B with a +40 10-bit top-left 4x4 patch, cfl422b10_8 485 -> 481 B, cfl422b10_8_coded 498 -> 498 B (same size, different bytes; +160 10-bit patch); 12-bit: cfl422b12_16 639 -> 632 B, cfl422b12_8 514 -> 510 B; every CFL target recon changed, luma SSE unchanged: 5,192,033 for the 10-bit 16x16 targets, 5,074,176 for the 10-bit 8x8 targets, 83,725,654 for cfl422b12_16 and 81,443,177 for cfl422b12_8) plus 6 of the 8 P3-8z explicit independent-predictor 4:2:2 targets (t422b10_16_V 1,847 -> 1,844 B, t422b10_16_H 1,846 -> 1,844 B, t422b10_16_PAETH 1,847 -> 1,844 B, t422b10_16_V_coded 1,881 -> 1,881 B (same size, different bytes), t422b12_16_V 1,909 -> 1,904 B, t422b12_8_V 1,478 -> 1,479 B; the exact-copy target leaf keeps its independent mode as the P3-8z unit tests confirm, while other 8x8/16x16 leaves in those grids now test CFL and can win on them; t422b10_8_V 1,400 B and t422b10_8_V_coded 1,415 B stayed identical); 28 strict controls byte-identical: 8 HBD 4:2:2 layouts made of 64x64 leaves only (128x128, 64x64, 192x128 and 104x104 at 10-bit and 12-bit; CFL is not allowed at 64x64), 6 8-bit grids (4:2:2 80x80/72x72/128x96, 4:2:0 80x80, 4:4:4 96x80, monochrome 80x80), 10 HBD 4:2:0/4:4:4/monochrome grids (five formats at 80x80 and 72x72) and 4 lossless streams (8-bit 4:2:2, 10-bit 4:2:2, 12-bit 4:2:2, 8-bit 4:4:4). Determinism bytes: grid80x80_C422p10 4,954; grid72x72_C422p10 4,124; grid128x96_C422p12 9,619; cfl422b10_16 607; cfl422b10_16_coded 612; cfl422b10_8 481; cfl422b12_16 632; t422b10_16_V 1,844; ctrl_grid128x128_C422p10 13,853; ctrl_grid80x80_C422 4,901; ctrl_grid80x80_C420p10 3,153; ctrl_grid80x80_C444p10 9,018. No committed artifact changed.
- Gates: Release CTest 25/25 in 337.64 s (`ctest_release_p3_8aa.log`); Debug ASan CTest 25/25 in 2254.70 s (`ctest_asan_p3_8aa.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_8aa.log`, ctest rc 0); GATE unchanged (`out_gate_p3_8aa.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_8aa.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_8aa.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_8aa.log`; doc unchanged); proof part 3 936 cases / 588.4 s (`size3_run_p3_8aa.log`; per-run logs `size3_*_p3_8aa.log`), part 4 1,392 cases / 883.3 s (`size4_run_p3_8aa.log`; per-run logs `size4_*_p3_8aa.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_8aa.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_8aa.log`).

Limits at P3-8aa: independent chroma UV mode search runs on the 8-bit 4:2:0 8x8/16x16/64x64, 8-bit 4:4:4 8x8/16x16, 8-bit 4:2:2 8x8/16x16, HBD 4:2:0 8x8/16x16/64x64, HBD 4:4:4 8x8/16x16 and HBD 4:2:2 8x8/16x16 lossy leaves; the 8-bit 4:2:2 64x64 leaves, 8-bit 4:4:4 64x64, HBD 4:4:4 64x64, HBD 4:2:2 64x64, monochrome, lossless and the legacy path stay UV_DC_PRED. CFL chroma search runs on the 8-bit 4:2:0 8x8/16x16, the 8-bit 4:4:4 8x8/16x16, the 8-bit 4:2:2 8x8/16x16, the HBD 4:2:0 8x8/16x16, the HBD 4:4:4 8x8/16x16 and the HBD 4:2:2 8x8/16x16 lossy leaves; it is not allowed on the 64x64 leaves (cfl_allowed = 0) and is not searched on lossless leaves. The 4:2:2 independent search and CFL candidate (both LBD and HBD twins) are mapped extensions of the reference 4:2:0 geometry; the HBD 8x16 / 4x8 variance instances are verbatim reference HIGHBD_VAR instances. The chroma coefficient-bit estimate uses the fixed zero skip/dc-sign contexts (pre-existing), and the full reference-shaped HBD full-RD low-delay P decision, non-reduced tx sets and the ssim/ac_bias/update_skip_ctx arms remain open. P3-9a leaves TX_MODE_SELECT plumbing landed with depth-0 emission only: the transform-depth search, content-adaptive partition search, HBD keyframe TX_MODE_SELECT and non-reduced tx sets remain open.

## keyframe TX_MODE_SELECT bitstream plumbing and depth-0 transform emission on the 8-bit generic keyframe grid (P3-9a) (2027-01-02)

P3-8aa finished the mapped CFL chroma search on the HBD 4:2:2 keyframe leaves. The 8-bit generic keyframe grid still coded the frame header in TX_MODE_LARGEST with no tx_mode_select bit and no per-leaf transform-size symbols, which blocks any transform-depth search on the keyframe path. P3-9a adds the keyframe TX_MODE_SELECT syntax: the frame context families, the intra tx_size depth symbol writer/reader and transform-context helpers, the depth-0 emission in the 8-bit leaf writers, the frame-header bit and the 8-bit grid caller wiring. The transform decisions themselves are unchanged (depth 0), so every reconstruction, coefficient and eob is byte-identical to P3-8aa; only the 8-bit lossy generic keyframe tile syntax and the adapted tx CDF state change.

- `src/l7_entropy/entropy.h` (+34) / `src/l7_entropy/entropy.cpp` (+108 / -1): `EcFrameContext` gains the transform-size / transform-partition CDF families `txfm_partition_cdf[21][CDF_SIZE(2)]` and `tx_size_cdf[4][3][CDF_SIZE(3)]`, initialized from the existing `txfm_partition_cdfs_default.inc` / `tx_size_cdfs_default.inc` extracts (`cabac_context_model.c:587`, `cabac_context_model.c:666`), reset by `resetEcFrameContextCounters` (`cabac_context_model.c:2011`, `cabac_context_model.c:2043-2046`) and included in `ecFrameCdfsEqual`; the `kMaxTxCats` / `kTxSizeContexts` / `kMaxTxDepth` / `kTxFmPartitionContexts` enum moves ahead of `EcFrameContext` and leaves `src/l7_entropy/inter_symbols.h` (-12). New keyframe intra surface: `kfTxSizeContext(above, left, hasAbove, hasLeft, bsize)` = `above[0] >= max_tx_wide` + `left[0] >= max_tx_high` with the availability masking of `get_tx_size_context` (`entropy_coding.c:4590-4624`); `setKfTxfmCtxs(tx_size, n8w, n8h, above, left)` writes the TU width/height bytes per mi (`set_txfm_ctxs`, `entropy_coding.c:4555-4573`); `writeKfTxSize` / `readKfTxSize` code the depth symbol at `tx_size_cdf[bsize_to_tx_size_cat(bsize)][txCtx]` with alphabet `max_depths + 1` (`write_selected_tx_size`, `entropy_coding.c:4626-4643`; aom `read_selected_tx_size`, `decodeframe.c:1127-1141`) and map depth through `txDepthToTxSize` (64x64: TX_64X64 / TX_32X32 / TX_16X16; 16x16: TX_16X16 / TX_8X8 / TX_4X4; 8x8: TX_8X8 / TX_4X4); lossless blocks code TX_4X4 with no symbol. `src/l6_pipeline/pipeline.h` (+4 / -2) / `src/l6_pipeline/pipeline.cpp` (+45 / -2): `KeyframeGridCtx` gains `txModeSelect`, `txfmAbove[1024]` and `txfmLeft[1024]`; new `emitKeyframeTxSize(g, miRow, miCol, size, txSize, bs, hasTop, hasLeft)` computes `kfTxSizeContext`, writes the tx_size symbol and updates the transform-context bytes. The 8-bit leaf writers (`encodeKeyframeGridLeaf64`, `encodeKeyframeGridLeaf16`, `encodeKeyframeGridLeaf8`) emit the depth-0 luma symbol (`TX_64X64` / `TX_16X16` / `TX_8X8` at `BLOCK_64X64` / `16X16` / `8X8`) after the mode info and filter-intra symbols and before the luma coefficients when `txModeSelect && !lossless`. `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeTilesQ` gain trailing `int txModeSelect = 0` and initialize the transform-context arrays to `INVALID_NEIGHBOR_DATA` per frame / per tile; the default 0 keeps the forced-inter driver, HBD grid and every existing test caller unchanged. `src/l8_bitstream/stream_writer.cpp` (+6 / -3) / `src/l8_bitstream/stream_writer.h` (+4 / -3): the frame-header `tx_mode` is now `frame.txModeSelect ? HD_TX_MODE_SELECT : HD_TX_MODE_LARGEST` for every frame (the header writer already writes the `tx_mode_select` bit whenever `coded_lossless` is 0, `src/l7_entropy/header_symbols.cpp:1535-1539`); lossless frames skip the bit and code no tx_size symbol. The previous `inter &&` gate is gone, so keyframe FrameConfigs can select TX_MODE_SELECT. `src/l20_api/av1_gpu_enc.cpp` (+22 / -11): the 8-bit generic keyframe grid callers pass `txModeSelect = 1` to `encodeFrameKeyframeGridQ` / `encodeFrameKeyframeTilesQ` and set `frame.txModeSelect` on the keyframe `FrameConfig` in `assembleLegacySingle`, `assembleLegacyTiles` and `emitAllIntraFrame`; the keyframe branch passes `kfTxSelect = (!hbd10 && !pinned) ? 1 : 0`. The pinned 64x64 legacy walk (`isPinned64`), the HBD grid (`encodeKeyframeTileGrid10` / `encodeKeyframeTilesGrid10`), lossless frames (no bit / no symbol) and the forced-inter driver's keyframe grid callers keep TX_MODE_LARGEST byte-identically.
- Coverage / mapping note: this slice is syntax plumbing only. Every 8-bit lossy generic keyframe leaf still codes its existing whole-block transform at depth 0 (`TX_64X64` for 64x64 leaves, `TX_16X16` for 16x16 leaves, `TX_8X8` for 8x8 leaves), so the luma/chroma reconstruction, quantized coefficients and eobs are byte-identical to P3-8aa; only the frame-header bit, per-leaf tx_size symbols, transform-context state and adapted tx CDFs are new. The reference allintra arm uses TX_MODE_SELECT with a transform-depth search (`product_coding_loop.c:5222-5371`); the depth search itself lands in the next slices. `txfm_partition_cdf` is carried in `EcFrameContext` and equal-compared but unused by the 8-bit keyframe grid (no split-tx partition symbols yet).
- `src/l7_entropy/tests/test_entropy.cpp` (+134): `P3-9a keyframe tx_size depth symbol and transform context round-trip`: writes/reads depth 0 (`TX_64X64`, ctx 0), depth 1 (`TX_32X32`, ctx 1 via a 64-byte left context) and depth 2 (`TX_16X16`, ctx 1 via a 64-byte above context), a 16x16 leaf depth 1 (`TX_8X8`) and an 8x8 leaf depth 1 (`TX_4X4`), checking the tx_size CDF array values against the reference default rows, the transform-context bytes written by `setKfTxfmCtxs` (byte width/height per mi, neighbours left untouched), reader/writer symmetry, adapted CDF-state equality and that an adapted context differs from a fresh default context (1 case / 43 assertions). `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+105 / -7): `runWalk` gains trailing `bool txModeSelect = false`; `ReadCtx` gains the tx-mode flag, the transform-context arrays (0xFF initial) and a tx-depth out-vector; `leaf()` reads the tx_size symbol with `kfTxSizeContext` / `readKfTxSize` and updates the context with `setKfTxfmCtxs` after filter-intra and before luma coefficients. Two new cases: `P3-9a: keyframe grid TX_MODE_SELECT emits depth-0 tx_size symbols (176x144 4:2:0)` (17 leaves, both 64x64 and 16x16, read-back depths all 0, recon / eobs / coeffs byte-identical to the TX_MODE_LARGEST walk, tile bytes differ) and `P3-9a: keyframe grid TX_MODE_SELECT depth-0 on mono, 4:4:4 and 4:2:2 grids` (128x64 grids: 2 leaves each, depths 0, recon identical, tile bytes differ). No existing P4-3 test was changed.
- RED: compile-failure RED at both layers. (1) l7 (`red_p3_9a_l7_build.log`): the new entropy test built against the pre-P3-9a headers fails with `error C2039: 'kfTxSizeContext': is not a member of 'entropy'` / `error C3861` at `test_entropy.cpp(2618)`, `writeKfTxSize` at `(2620)` and `setKfTxfmCtxs` at `(2621)`. (2) l6 (`red_p3_9a_l6_build.log`): the new P4-3 tests built against HEAD (P3-8aa sources, P3-9a test file) fail with `error C2660: 'pipeline::encodeFrameKeyframeGridQ': function does not take 24 arguments` at `test_p4_3_keyframe_grid.cpp(101)` and `error C2039: 'kfTxSizeContext'` / `'readKfTxSize'` / `'setKfTxfmCtxs': is not a member of 'entropy'` at `(260)`, `(264)`, `(267)`. After the implementation was added, one assertion was adjusted: the 128x64 4:4:4 and 4:2:2 tile lengths happened to stay equal (6,114 B and 3,414 B) because the extra symbols are absorbed by arithmetic-coder byte rounding, so the second case compares tile content (`sel.tile != base.tile`) rather than length; the 176x144 case shows both length (13,581 -> 13,586 B) and content change.
- GREEN (`green_p3_9a_l7.log`: 1 case / 43 assertions; `green_p3_9a_l6_new.log` the two new cases: 2 cases / 522 assertions; `green_p3_9a_l6.log` P3-9a filter: 6 cases / 1,480 assertions including four pre-existing partition-search P3-9a tests). Full l6 (`green_p3_9a_l6_full.log`): 761/761 cases, 1,528,757 assertions (was 759/759, 1,528,235 at P3-8aa), 52.2 s. Full l7 (`l7_after_p3_9a.log`): 157/157 cases, 109,055 assertions (was 156/156, 109,012). Other suites (`suites_after_p3_9a.log`): l7 157/157 (109,055), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (926,886).
- `probe_p3_9a.py` 79 cases plus 12 determinism re-checks, `cases=79 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-8aa CLI `av1_gpu_cli_p3_8aa.exe` 2,103,808 B, new = P3-9a CLI `av1_gpu_cli_p3_9a.exe` 2,106,368 B; both libdav1d and libaom-av1 decode == recon on every old and new case; the recon raw is byte-identical old vs new on all 79 cases): 61 changed streams = all 8-bit lossy generic keyframe grids tested, covering 4:2:0 (128x64, 128x128, 192x128, 176x168, 176x144, 80x80, 72x72, 96x80, 128x96, 72x88, 88x72, 40x48, 32x32, 1280x720 at qp=100; 128x128 at qp=20), 4:4:4, 4:2:2 and monochrome (13 grids each at qp=100), the 512x512 OBS-like 4:2:0 fixtures (`obs512_bars`: horizontal flat bars with sharp edges straddling 64-row leaf boundaries, 492 -> 497 B; `obs512_flat`: flat bars in whole 64-row blocks, 94 -> 98 B), multi-tile grids (`--tiles 2x1` 128x128 8,424 -> 8,428 B; `--tiles 2x2` 256x128 17,010 -> 17,014 B), the 64x64 4:2:0 `--restoration` two-pass stream (2,168 -> 2,168 B, same size different bytes) and the two-frame all-intra streams (every probe fixture has two frames, so each grid case exercises two KEY_FRAMEs with fresh default CDFs; single-frame syntax is covered by the re-baselined golden artifacts through `av1_cli_tests` and the conformance matrix). 18 strict controls byte-identical: pinned 64x64 4:2:0 / mono legacy keyframes, five 8-bit lossless grids, nine HBD grids (10-bit 4:2:0, 4:4:4, 4:2:2, mono; 12-bit 4:2:0, 4:4:4, 4:2:2; 128x128/80x80/72x72/128x96), a 10-bit 4:4:4 lossless stream and a 128x128 `--gop 4` low-delay P stream (its KEY_FRAME uses the forced-inter driver's grid emission, TX_MODE_LARGEST). Determinism bytes: obs512_bars 497; obs512_flat 98; grid128x128_C420 8,199; grid128x128_C444 24,495; grid72x72_C422 4,091; grid80x80_Cmono 1,473; rest64 2,168; tiles2_128x128 8,428; allintra2f_128x128_C420 8,199; ctrl_pinned64 2,143; ctrl_grid128x128_C420p10 8,240; ctrl_ldp_gop4_128x128 5,455. Committed artifacts: nine `src/l8_bitstream/tests/goldens/` `.obu` files re-baselined from the new CLI on the held single-frame grid fixture formulas, with every recon raw byte-identical: grid_128x64 2,085 -> 2,086 B (sha 1C67FFB1... -> C5C7A46D...), grid_128x128 4,107 -> 4,108 B (0CC4BFB7... -> AF851359...), grid_192x128 6,128 -> 6,130 B (B9AEC922... -> CC6615E9...), grid_176x168 9,043 -> 9,044 B (A85A6228... -> 296FAC40...), grid_128x64_mono 716 -> 717 B (251C0367... -> 96F93F5F...), keyframe_176x144 6,802 -> 6,804 B (642BC861... -> F8736CF8...), keyframe_1280x720 218,892 -> 218,900 B (D5104516... -> 7D3287BB...), 128x128_tiles2 4,201 -> 4,203 B (95F28F8A... -> 8598D53A...), 256x128_tiles4 8,513 -> 8,516 B (507C38B2... -> CE861C43...). All other committed `.obu` artifacts (HBD, lossless, pinned 64x64, inter, F0/F1 streams) are byte-identical.
- Gates: Release CTest 25/25 in 322.09 s (`ctest_release_p3_9a.log`); Debug ASan CTest 25/25 in 2216.66 s (`ctest_asan_p3_9a.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_9a.log`, ctest rc 0); GATE unchanged (`out_gate_p3_9a.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_9a.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_9a.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_9a.log`; doc regenerated, 18 lines changed: the re-baselined artifact byte sizes and the 8-bit lossy keyframe CLI scratch streams deblock/cdef/bitrate); proof part 3 936 cases / 575.2 s (`size3_run_p3_9a.log`; per-run logs `size3_*_p3_9a.log`), part 4 1,392 cases / 861.9 s (`size4_run_p3_9a.log`; per-run logs `size4_*_p3_9a.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_9a.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_9a.log`).

Limits at P3-9a: TX_MODE_SELECT is emitted only by the 8-bit lossy generic keyframe grid (single-tile, multi-tile, restoration two-pass, all-intra multi-frame); the pinned 64x64 legacy keyframe walk, the HBD grid, lossless frames and the forced-inter driver's keyframe grids stay TX_MODE_LARGEST. All 8-bit grid leaves still code depth 0 (one TX_64X64 / TX_16X16 / TX_8X8 luma TU, chroma unchanged); the transform-depth search (`product_coding_loop.c:5222-5371`: depth 0/1/2 for 64x64 and 16x16, depth 0/1 for 8x8, with per-TU TXT at <=32x32 and DCT-only TX_64X64) is the next slice, followed by content-adaptive partition search on the generic keyframe grid (8-pixel boundaries, flat rows flat-only). `txfm_partition_cdf` is carried and comparison-checked but no transform-partition symbols are emitted yet. P3-9b lands the 64x64-leaf depth search (heuristic: luma mode fixed from the depth-0 search); the 16x16/8x8 keyframe leaf depth search, joint mode+depth re-search, content-adaptive partition search and HBD keyframe TX_MODE_SELECT remain open.

## 64x64 keyframe leaf luma transform-depth search on the 8-bit generic keyframe grid (P3-9b) (2027-01-02)

P3-9a landed the keyframe TX_MODE_SELECT syntax with depth-0 emission only. P3-9b wires the 64x64 keyframe leaf luma transform-depth search: depth 0 keeps the whole-block TX_64X64 DCT_DCT, depth 1 splits into four raster-order TX_32X32 DCT_DCT TUs and depth 2 splits into sixteen TX_16X16 TUs with the P3-7a DTT4_IDTX intra TXT search. For depth > 0 each TU is intra-predicted from the current reconstruction (earlier TUs of the same leaf plus the leaf's outer neighbours), with the reference availability rules and the block-level above/left neighbour modes for the intra edge-filter type; per-TU spatial SSE and coefficient bits plus the tx_size symbol estimate drive the depth RD choice, and prev_depth_coeff_exit_th = 1 skips deeper depths after a zero-coefficient winner. Partial edge 64x64 blocks keep depth 0 (get_start_end_tx_depth end = 0). The luma mode/angle is still the depth-0 mode-search winner (named heuristic; the reference searches per candidate). All nine committed 8-bit lossy grid OBU+recon pairs are re-baselined because the selected transforms and reconstructions change; every other committed artifact is byte-identical.

- `src/l6_pipeline/pipeline.h` (+6 / -2) / `src/l6_pipeline/pipeline.cpp` (+354 / -25): new `LumaTxChoice64` (txDepth, tuCount, tuSize, per-TU txType/eob/qc/dq, 64x64 recon), `buildLumaTxDepth0_64` and `keyframeLumaTxSearch64(g, px, py, W, H, hasTop, hasLeft, aboveMode, leftMode, txCtx, luma, out)`; `IntraModeChoice64` gains the chosen candidate's `coeffBits`/`sse`; `encodeKeyframeGridLeaf64` runs the depth search after the depth-0 luma-mode and chroma searches, emits the winning depth (`emitKeyframeTxSize` with `TX_64X64`/`TX_32X32`/`TX_16X16`, then the 1/4/16 luma `writeBlockCoeffs` calls in raster order at the TU origins) and copies the winner's 64x64 recon; luma `coeffsY` storage becomes 4096 int32 per leaf (depth 0: compacted 1024 at offset 0; depth 1: four 1024-slot TUs; depth 2: sixteen 256-slot TUs at `tu * T * T`), also in `encodeKeyframeGridLeaf16`/`Leaf8` (first 256 / 64 entries); `encodeFrameKeyframeGridQ` and `encodeFrameKeyframeTilesQ` gain trailing `int txDepthSearch = 0, std::uint16_t* leafTUEobsOut = nullptr, int* leafTxDepthOut = nullptr` (per-TU luma eobs, leafCount * 16; per-leaf chosen luma tx depth, leafCount entries) wired through `KeyframeGridCtx`. `src/l20_api/av1_gpu_enc.cpp` (+28 / -15): the 8-bit generic keyframe grid call sites pass `txDepthSearch = 1` (single-tile, two-pass restoration and multi-tile), the two luma coefficient buffers (single/multi-tile) are sized leafCount * 4096, and the walk's per-leaf `leafTxDepth` is threaded into `deblockEncRecon` for the keyframe deblock walk. `src/l6_pipeline/deblock_apply.h` (+6 / -1) / `src/l6_pipeline/deblock_apply.cpp` (+37 / -8): `applyDeblockToRecon8` gains trailing `const int* leafTxDepth = nullptr, int leafTxCount = 0`; the keyframe tree walk (`keyframeTreeWalk`) assigns each leaf's MI cells the chosen luma tx depth (validated against the expected leaf count) so the deblock loop filter's `getTransformSize`/transform-edge mask and filter length match the decoder on depth-1/2 blocks. The pinned 64x64 legacy path keeps all-zero txDepth, and the low-delay P per-64x64 `DeblockBlockInfo` override is unchanged.
- Reference path: `perform_tx_partitioning` (`product_coding_loop.c:5222-5371`) for a full 64x64 intra block, start depth 0, end depth 2 (a block not fully inside the aligned frame keeps end = 0, `get_start_end_tx_depth`, `product_coding_loop.c:6635-6674`); depth table `txDepthToTxSize` (64x64: TX_64X64 / TX_32X32 / TX_16X16); TUs in intra raster order (`tx_org[BLOCK_64X64][0][depth]`, `transforms.c:59-67`); per-TU intra prediction for depth > 0 from the current reconstruction (`av1_intra_luma_prediction`, `product_coding_loop.c:3960-4025`) with the full-leaf availability rules of libaom `av1_predict_intra_block` (`reconintra.c:1732-1820`: `n_top_px`/`n_left_px` from block-level up/left or TU row/col offset, `has_top_right`/`has_bottom_left` for a 64x64 block under PARTITION_NONE); per-TU tx_type search: TX_64X64 and TX_32X32 are DCTONLY under reduced_tx_set = 1 (DCT_DCT only, no tx-type symbol), TX_16X16 uses the P3-7a DTT4_IDTX intra TXT search (`chooseIntraLumaTxt<16>`); spatial SSE << 4 distortion; the tx_size symbol estimate `me.txSizeFacBits[3][ctx][depth]` added to the luma coefficient bits before `RDCOST(lambda, coeffBits + txSizeBits, sse << 4)`; `prev_depth_coeff_exit_th = 1` skips deeper depths when the best depth so far has zero coefficients; strict < keeps the lower depth on ties. Edge-filter fix found by the decoder probe: the intra edge-filter type (`get_intra_edge_filter_type`, libaom `reconintra.c:974-987`) uses the block-level `xd->above_mbmi`/`left_mbmi` neighbour modes (smooth or not) for every TU in the 64x64 block, not the current block's own mode for interior TUs, so the per-TU prediction passes the leaf's above/left neighbour modes to `buildIntraPredictors` for all TUs.
- Named deviation / heuristic: the luma mode/angle is the P3-8f depth-0 (TX_64X64) mode-search winner and the depth search then picks the transform depth for that fixed mode; the reference runs `perform_tx_partitioning` inside the per-candidate full loop so every luma mode candidate is scored at its own best depth. The coefficient-bit estimate keeps the pre-existing fixed zero skip / dc-sign contexts and frame-start rate tables; chroma is independent of the luma depth (the 64x64 chroma paths are unchanged, no CFL at 64x64). The search is enabled only when `txModeSelect`, `txDepthSearch`, `qindex > 0` and the TXT tables exist, and only on full 64x64 leaves.
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+228 / -30): `runWalk` gains trailing `bool txDepthSearch = false`; `WalkOut` gains `tuEobsY` (leafCount * 16) and luma `coeffsY` becomes leafCount * 4096; `ReadCtx::leaf` reads the depth symbol and, for a 64x64 leaf at depth 1/2, reads the 4 TX_32X32 or 16 TX_16X16 TUs (P3-7a TXT for depth 2), comparing every TU's eob with `tuEobsY`, its coefficients with the `idx*4096 + tu*T*T` slots, the last TU eob with `eobsY`, and CDF equality with the writer; `readBack` gains a trailing `requireLumaEnergy` flag for the flat control. Five new cases: `P3-9b: keyframe 64x64 leaf TX-depth search selects depth 1 for a 32x32 block checker` (128x128, cell 32: all 4 leaves depth 1, recon differs from the depth-0 walk), `P3-9b: keyframe 64x64 leaf TX-depth search selects depth 2 for a 16x16 block checker` (128x128, cell 16: all 4 leaves depth 2), `P3-9b: keyframe 64x64 leaf TX-depth search keeps depth 0 on a flat leaf and skips deeper depths` (128x64 flat: tile bytes and recon equal the txDepthSearch=0 walk; all depths 0, tuEobsY all 0 - prev_depth_coeff_exit_th), `P3-9b: partial edge 64x64 leaves keep depth 0 (get_start_end_tx_depth end=0)` (176x168: leaves 2,5,6,7,8 are partial edge blocks -> depth 0; full leaves 0,1,3,4 in 0..2), and `P3-9b: keyframe 64x64 leaf TX-depth search on mono, 4:4:4 and 4:2:2 grids` (128x64 checker16: 2 leaves, both depth 2 in all three chroma formats). No existing P4-3 test was changed apart from the shared harness. `src/l6_pipeline/tests/test_p4_4_tiles.cpp` (+4 / -2) and `src/l6_pipeline/tests/test_restoration_wiring.cpp` (+2 / -1): luma coefficient buffers widened to 4096 per leaf (their callers keep txDepthSearch = 0).
- RED: compile-failure RED (`red_p3_9b_l6_build.log`): the new test file built against the pre-P3-9b API fails with `error C2660: 'pipeline::encodeFrameKeyframeGridQ': function does not take 26 arguments` at `test_p4_3_keyframe_grid.cpp(107)`. After adding the implementation the first full l6 run exposed a stride regression: 684 passed / 81 failed, 2,008 failed assertions of 1,529,349, because `encodeKeyframeGridLeaf16` and `encodeKeyframeGridLeaf8` still wrote `coeffsY` at the old 1024 stride while the read-back used the new 4096 stride; moving them to `idx * 4096` made the full suite green. The first CLI probe then found a real decoder mismatch: `grid128x128_C420_q20` (1,146 recon bytes differed from both libdav1d and libaom) and `tiles2_128x128_C420` (1,704 bytes), confined to the bottom-right 64x64 leaf; mapping the diffs per 16x16 TU and diagnosing the TX types and edge filter showed that per-TU prediction must pass the leaf's block-level above/left neighbour modes to the intra edge-filter type for interior TUs too (`get_intra_edge_filter_type` uses `xd->above_mbmi`/`left_mbmi`); with that fix both decoders match recon on every case. Experiment evidence: removing top-right/bottom-left availability raised the diffs to 4,355 / 7,829; disabling the edge filter raised them to 17,752 / 23,935. The conformance matrix then exposed a second real decoder mismatch on the two deblock-filtered rows: B-33 (deblock_176x144) differed in 79 luma bytes and B-40 (full-chain rest_64 --restoration --deblock --cdef) in 64 luma bytes from both decoders, because the keyframe deblock driver still recorded txDepth 0 for every MI cell; threading the walk's chosen per-leaf depth into the keyframe deblock MI grid fixed both rows and the matrix was rerun PASS 72 / FAIL 0 / SKIP 0.
- GREEN: `green_p3_9b_l6_new.log` (the five new cases: 5 cases / 880 assertions; the three keyframe depth cases alone were 3 cases / 372 assertions before the chroma-format case was added); `green_p3_9b_l6_full.log`: 766/766 cases, 1,529,637 assertions (was 761/761, 1,528,757 at P3-9a; +5 cases / +880 assertions), 52.4 s. Other suites (`suites_after_p3_9b.log`): l7 157/157 (109,055), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (1,043,495).
- `probe_p3_9b.py` 88 cases plus 15 determinism re-checks, `cases=88 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-9a CLI `av1_gpu_cli_p3_9a.exe` 2,106,368 B, new = P3-9b CLI `av1_gpu_cli_p3_9b.exe` 2,113,536 B; both libdav1d and libaom-av1 decode == recon on every old and new case): 57 changed streams = every 8-bit lossy generic grid tested that contains at least one full 64x64 leaf, covering 4:2:0/4:4:4/4:2:2/monochrome grids (128x64, 128x128, 192x128, 176x168, 176x144, 80x80, 72x72, 96x80, 128x96, 72x88, 88x72 at qp 100; 1280x720 4:2:0; 128x128 qp 20), the two-frame all-intra streams, `--tiles 2x1` 128x128 and `--tiles 2x2` 256x128, the 64x64 `--restoration` two-pass stream, the block-checker fixtures (32x32 and 16x16 cells at 128x128 and 512x512) and the 512x512 OBS-like frames (`obs512_bars`: flat bars with edges straddling 64-row leaves 497 -> 627 B; `obs512_blocks`: 16x16 block pattern 16,011 -> 2,273 B). Every one of the 57 changed streams has LOWER luma SSE than the P3-9a depth-0 stream (sse_improved_count=57, sse_regressed_count=0): obs512_bars 7,791,681 -> 53,540; obs512_blocks 119,714,390 -> 12,345; chk32_128x128 2,706,767 -> 6,684; chk16_128x128 7,971,615 -> 12,345; chk32_512x512 41,326,757 -> 6,684; chk16_512x512 119,714,390 -> 12,345; grid128x128_C420 3,722,201 -> 120,066 (8,199 -> 11,210 B); grid1280x720_C420 215,420,195 -> 6,186,036 (439,195 -> 527,482 B); grid128x128 qp20 3,668,202 -> 10,991 (15,426 -> 21,449 B); tiles2 3,713,913 -> 144,502 (8,428 -> 12,467 B); tiles4 7,811,870 -> 260,050 (17,014 -> 22,804 B); rest64 782,164 -> 27,789 (2,168 -> 3,232 B). 31 streams byte-identical: the 16x16-leaf-only grids (32x32 and 40x48 in all four formats; no 64x64 leaf), `obs512_flat` (flat bars in whole 64-row blocks, luma SSE 0), the pinned 64x64 4:2:0/mono legacy keyframes, five 8-bit lossless grids, nine HBD grids, the 10-bit lossless stream and the 128x128 `--gop 4` low-delay P stream. Determinism bytes: chk32_128x128 114; chk16_128x128 380; chk16_512x512 2,242; obs512_bars 627; obs512_flat 98; obs512_blocks 2,273; grid128x128_C420 11,210; grid128x128_C444 27,505; grid72x72_C422 5,106; grid80x80_Cmono 2,518; rest64 3,232; tiles2_128x128 12,467; ctrl_pinned64 2,143; ctrl_grid128x128_C420p10 8,240; ctrl_ldp_gop4_128x128 5,455. Committed artifacts: nine `src/l8_bitstream/tests/goldens/` `.obu` + recon `.raw` pairs re-baselined from the new CLI on the held single-frame grid fixture formulas (`rebuild_goldens_p3_9b.py --apply`; `--verify` reports all nine byte-identical to the CLI): grid_128x64 obu 2,086 -> 2,937 B (sha C5C7A46D... -> 4D2ADC87...), raw sha A107F969... -> 099D7006...; grid_128x128 4,108 -> 5,617 B (AF851359... -> 93E5236F...), raw BFA8653D... -> 1D2FE1E0...; grid_192x128 6,130 -> 8,068 B (CC6615E9... -> 030FA852...), raw F63A9AA7... -> 6D9C39B0...; grid_176x168 9,044 -> 10,635 B (296FAC40... -> 820C352A...), raw 153C7276... -> D0E79722...; grid_128x64_mono 717 -> 1,569 B (96F93F5F... -> 5535E96C...), raw 9EDEBEF5... -> 56FFFD1C...; keyframe_176x144 6,804 -> 8,351 B (F8736CF8... -> 102B13C1...), raw 992654C1... -> D7841A99...; keyframe_1280x720 218,900 -> 263,710 B (7D3287BB... -> 15AE69A8...), raw 46CAB8F9... -> B8A0BF21...; 128x128_tiles2 4,203 -> 6,193 B (8598D53A... -> A0BDE710...), raw 0CCF761C... -> 212D4775...; 256x128_tiles4 8,516 -> 11,403 B (CE861C43... -> 03645707...), raw B4A280A6... -> C81131D0.... Recon raw lengths are unchanged on all nine. All other committed `.obu`/`.raw` artifacts (HBD 10-bit 128, lossless 64/128, pinned 64x64 color/d4..d64, inter and F0/F1 streams) are byte-identical.
- Gates: Release CTest 25/25 in 337.14 s (`ctest_release_p3_9b.log`); Debug ASan CTest 25/25 in 2252.39 s (`ctest_asan_p3_9b.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` in `asan_build_p3_9b.log`, ctest rc 0); GATE unchanged (`out_gate_p3_9b.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_9b.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_9b.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_9b.log`, rerun with the final CLI; doc regenerated, 20 lines changed: the re-baselined artifact byte sizes/recon and the 8-bit lossy keyframe CLI/deblock scratch streams; the deblock_176x144 and rest_full full-chain rows decode == recon after the deblock txDepth wiring); proof part 3 936 cases / 586.0 s (`size3_run_p3_9b.log`; per-run logs `size3_*_p3_9b.log`), part 4 1,392 cases / 855.6 s (`size4_run_p3_9b.log`; per-run logs `size4_*_p3_9b.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_9b.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_9b.log`).

Limits at P3-9b: the transform-depth search runs on full 64x64 leaves of the 8-bit lossy generic keyframe grid only; partial edge 64x64 blocks stay at depth 0 (`get_start_end_tx_depth`), and the 16x16/8x8 keyframe leaves still emit depth 0 (their depth search is the next slice). The luma mode/angle is the depth-0 winner (named heuristic; not a joint mode+depth re-search), chroma is independent of the luma depth, and the coefficient-bit estimate keeps the fixed zero skip/dc-sign contexts. HBD keyframe leaves remain TX_MODE_LARGEST / depth 0; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms and the full reference-shaped HBD full-RD low-delay P decision remain open. P3-9c lands the 16x16/8x8 leaf depth search (heuristic: luma mode fixed from the depth-0 search); joint mode+depth re-search, content-adaptive partition search and HBD keyframe TX_MODE_SELECT remain open.

## 16x16 and 8x8 keyframe leaf luma transform-depth search on the 8-bit generic keyframe grid (P3-9c) (2027-01-02)

P3-9b landed the 64x64-leaf luma transform-depth search. P3-9c extends the same search to every 16x16 and 8x8 leaf of the 8-bit lossy generic keyframe grid: a 16x16 leaf compares depth 0 (one TX_16X16), depth 1 (four raster-order TX_8X8 TUs with the P3-7a DTT4_IDTX intra TXT search) and depth 2 (sixteen TX_4X4 TUs with intra TXT), and an 8x8 leaf compares depth 0 (one TX_8X8) and depth 1 (four TX_4X4 TUs). For depth > 0 each TU is intra-predicted from the current reconstruction with the libaom has_tr/has_bl 16x16 and 8x8 availability tables and the block-level above/left neighbour modes for the edge-filter type; per-TU spatial SSE and coefficient bits plus the tx_size symbol estimate drive the depth RD choice, and prev_depth_coeff_exit_th = 1 skips deeper depths after a zero-coefficient winner. The luma mode/angle remains the depth-0 leaf-size winner (named heuristic). Only two committed artifacts change (keyframe_176x144 and keyframe_1280x720, the two 8-bit lossy grid goldens with 16x16 leaves at the frame right/bottom edges); every other committed artifact is byte-identical.

- `src/l6_pipeline/pipeline.cpp` (+417 / -40): `intraTxtTransform<B>`/`chooseIntraLumaTxt<B>` extended to B=4 (TX_4X4 DTT4_IDTX intra TXT search - DCT_DCT, ADST_DCT, DCT_ADST, ADST_ADST, IDTX - via `fwdTxfm2d4x4`/`quantizeFp4x4`/`invTxfm2dAdd4x4` with luma scan `lscan4`; the TX_4X4 tx-type rate row is zero in the pinned reference, as for TX_8X8); `IntraModeChoice<B>` gains the chosen candidate's `coeffBits`/`sse`; new availability tables `kKfHasTr16x16`/`kKfHasBl16x16`/`kKfHasTr8x8`/`kKfHasBl8x8`, helper templates `keyframeTuTopRightPx<T>`/`keyframeTuBottomLeftPx<T>`, `LumaTxChoiceT<B>` (txDepth, tuCount, tuSize, per-TU txType/eob/qc/dq, leaf recon), `buildLumaTxDepth0<B>` and `keyframeLumaTxSearchT<B>` (kMaxDepth 2 for 16x16 and 1 for 8x8, kCat 1 for 16x16 and 0 for 8x8, prev_depth_coeff_exit_th = 1, strict <); `encodeKeyframeGridLeaf16` searches depth 0..2 (TX_16X16 / four raster-order TX_8X8 TUs / sixteen TX_4X4 TUs) and `encodeKeyframeGridLeaf8` searches depth 0..1 (TX_8X8 / four TX_4X4 TUs), both before the chroma search so the CFL candidate derives its AC input from the winning luma reconstruction; the emission writes the winning tx_size depth symbol and the 1/4/16 luma `writeBlockCoeffs` calls in raster order at the TU origins, and storage keeps luma `coeffsY` at `idx*4096 + tu*T*T` (depth 0 compacted at offset 0), per-TU eobs in `tuEobsY` (the leaf's `eobsY` is the last TU's eob) and the chosen depth in `txDepthOut`. No API change: the P3-9b trailing `txDepthSearch`/`leafTUEobsOut`/`leafTxDepthOut` parameters now cover every leaf size. `src/l20_api/av1_gpu_enc.cpp`: no change - the P3-9b call sites already pass `txDepthSearch = 1` and the per-leaf `leafTxDepth` vector, and `keyframeTreeWalk` in `src/l6_pipeline/deblock_apply.cpp` already maps each leaf's chosen luma tx depth to its MI cells for every leaf size, so the 16x16/8x8 depths flow into the keyframe deblock filter grid without a further source change.
- Reference path: `perform_tx_partitioning` (`product_coding_loop.c:5222-5371`) for a full 16x16 intra block (depths 0..2: TX_16X16 / four TX_8X8 / sixteen TX_4X4) and 8x8 intra block (depths 0..1: TX_8X8 / four TX_4X4); `get_end_tx_depth` (`product_coding_loop.c:4059-4071`) gives 2 for 16x16 and 1 for 8x8, and every 16x16/8x8 keyframe leaf is a full block inside the frame and tile by the keyframe geometry rule (partial edge blocks exist only at 64x64 and stay depth 0); TUs in intra raster order (`tx_org`, `transforms.c:59-67`); per-TU intra prediction for depth > 0 from the current reconstruction (`av1_intra_luma_prediction`, `product_coding_loop.c:3960-4025`) with the full-leaf availability rules of libaom `av1_predict_intra_block` (`reconintra.c:1732-1820`; `has_top_right`/`has_bottom_left` derived from the libaom `has_tr_8x8`/`has_tr_16x16`/`has_bl_8x8`/`has_bl_16x16` tables, `reconintra.c:88-91`, `:99-101`, `:275-278`, `:285-287`, for sb_size 64 and PARTITION_NONE, clamped to the frame and tile); per-TU tx_type search: TX_16X16, TX_8X8 and TX_4X4 all use the P3-7a DTT4_IDTX intra TXT set under reduced_tx_set = 1; spatial SSE << 4 distortion; the tx_size symbol estimate `me.txSizeFacBits[kCat][ctx][depth]` (kCat 1 for 16x16, 0 for 8x8) added to the luma coefficient bits before `RDCOST(lambda, coeffBits + txSizeBits, sse << 4)`; `prev_depth_coeff_exit_th = 1` skips deeper depths when the best depth so far has zero coefficients; strict < keeps the lower depth on ties; per-TU edge-filter neighbour modes are the block-level above/left modes.
- Named deviation / heuristic: as P3-9b, the luma mode/angle is the depth-0 mode-search winner for that leaf size and the depth search then picks the transform depth for that fixed mode; the reference runs `perform_tx_partitioning` inside the per-candidate full loop so every luma mode candidate is scored at its own best depth. The coefficient-bit estimate keeps the pre-existing fixed zero skip / dc-sign contexts and frame-start rate tables. Chroma is independent of the luma depth (the 16x16/8x8 CFL candidates now read the winning-depth luma reconstruction as their AC input). The search is enabled only when `txModeSelect`, `txDepthSearch`, `qindex > 0` and the TXT tables exist; lossless leaves keep the existing lossless path.
- `src/l6_pipeline/tests/test_p4_3_keyframe_grid.cpp` (+128 / -14): `ReadCtx::leaf` generalizes the multi-TU read-back to 16x16 leaves (depth 1: four TX_8X8 TUs; depth 2: sixteen TX_4X4 TUs) and 8x8 leaves (depth 1: four TX_4X4 TUs), reading each TU's eob and coefficients at `idx*4096 + tu*T*T`, comparing the last TU eob with the leaf's `eobsY`, checking the TX_4X4/TX_8X8/TX_16X16 tx_type allowed set (DCT/ADST/IDTX; TX_32X32 stays DCT_DCT) and CDF equality with the writer. Five new cases: `P3-9c: 16x16 leaf TX-depth search selects depth 1 for an 8x8 block checker` (32x32, cell 8: all 4 leaves depth 1; tile and recon differ from the txDepthSearch=0 walk), `P3-9c: 16x16 leaf TX-depth search selects depth 2 for a 4x4 block checker` (32x32, cell 4: all 4 leaves depth 2), `P3-9c: 16x16 leaf TX-depth search keeps depth 0 on a flat grid and skips deeper depths` (32x32 flat: all depths 0, tile and recon equal the base walk, tuEobsY all 0 - prev_depth_coeff_exit_th), `P3-9c: 8x8 leaf TX-depth search selects depth 1 for a 4x4 block checker` (24x8, cell 4: 3 leaves, all depth 1) and `P3-9c: 8x8 leaf TX-depth search keeps depth 0 on a flat grid` (24x8 flat: all depths 0).
- RED: behavioural RED (`red_p3_9c_l6.log`): the five new cases plus four pre-existing `*P3-9c*` partition-search cases ran against the pre-P3-9c code: 9 cases / 6 passed / 3 failed, 428 assertions / 15 failed; the three depth expectation cases failed at `test_p4_3_keyframe_grid.cpp(4227)` `CHECK( d == 1 )`, `(4244)` `CHECK( d == 2 )` and `(4279)` `CHECK( d == 1 )` (four leaves each on the 32x32 checker8 and checker4 cases and three 8x8 leaves on the 24x8 checker4 case; the two flat controls and the four pre-existing partition tests passed). The read-back harness extension compiled against the pre-P3-9c code, so no compile-failure RED was needed; the first build after the implementation was green.
- GREEN: `green_p3_9c_l6_new.log`: the five new depth cases 5 cases / 674 assertions passed; `green_p3_9c_l6_full.log`: 771/771 cases, 1,530,535 assertions (was 766/766, 1,529,637 at P3-9b; +5 cases / +898 assertions), 51.9 s. Other suites (`suites_after_p3_9c.log`): l7 157/157 (109,055), l8 68/68 (11,585), l15 312/312 (31,611), l16 458/458 (7,402,982), l17 205/205 (167,885), l19 84/84 (187,244), l9 379/379 (292,356), av1_cli_tests 79/79 (1,041,886); `release_build_p3_9c.log` rc 0.
- `probe_p3_9c.py` 118 cases plus 18 determinism re-checks, `cases=118 failed=0 ALL_OK=True`, `PROBE_OK=True` (old = P3-9b CLI `av1_gpu_cli_p3_9b.exe` 2,115,584 B, new = P3-9c CLI `av1_gpu_cli_p3_9c.exe` 2,130,432 B sha256 a473abc4a4e054223c027d5951c1cc28ec806d4f5f68b8862d6e51c31d6b48b7; both libdav1d and libaom-av1 decode == recon on every old and new case): 48 changed streams = the 8-bit lossy generic grids whose 16x16/8x8 leaves pick a deeper depth, covering 4:2:0/4:4:4/4:2:2/monochrome grids (176x144, 80x80, 72x72, 96x80, 128x96, 72x88, 88x72, 32x32 at qp 100; 1280x720 4:2:0), the block-checker fixtures that exercise 16x16/8x8 leaves (32x32 cells 8 and 4; 24x8 cell 4; 24x24 cells 8 and 4; 24x24 cell 4 in 4:4:4/4:2:2/mono; 24x8 cell 4 in 4:4:4), qp 20 checker4 fixtures (24x24 and 24x8), 72x72 cell 4, and `--tiles 2x1` 72x72 cell 4 / 80x80 / 176x144. Every one of the 48 changed streams has LOWER luma SSE (sse_improved_count=48, sse_regressed_count=0, sse_equal_count=0): grid32x32 2,907 -> 1,411 (225 -> 185 B); grid72x72 45,308 -> 44,116; grid80x80 53,149 -> 47,815; grid96x80 61,455 -> 51,914; grid128x96 91,307 -> 81,845; grid176x144 1,810,342 -> 1,802,021; grid1280x720 6,186,036 -> 6,139,680 (527,482 -> 525,004 B); chk8_32x32 3,376 -> 512 (255 -> 72 B); chk4_32x32 4,304 -> 1,024 (265 -> 155 B); chk4_24x8 720 -> 192 (85 -> 57 B); chk4_24x24 2,848 -> 576 (185 -> 109 B); chk4_24x8 qp20 84 -> 0; chk4_24x24 qp20 326 -> 0; chk4_72x72 28,962 -> 22,777; tiles2_72x72_chk4 26,831 -> 22,497 (1,157 -> 1,031 B); tiles2_80x80 55,439 -> 46,959; tiles2_176x144 1,819,022 -> 1,810,668. 70 streams byte-identical: every grid made only of full 64x64 leaves (128x64, 128x128, 192x128, 176x168 in all four formats; 128x128 qp20), the checkers on pure 64x64-leaf grids (chk16/chk32 128x128 and 512x512, chk8/chk4 64x64 and 128x128, obs512_blocks), chk8_72x72, the smooth grids where depth 0 wins (24x24, 24x8, 32x8 and 40x48 in all four formats), the OBS 512x512 bars/flat fixtures, pure-64x64 tiles 128x128 2x1 and 256x128 2x2, rest64, all-intra 128x128, seven 8-bit lossless grids, ten HBD grids/streams, and the 128x128 --gop 4 low-delay P stream. Determinism byte counts: chk8_128x128 3,640; chk4_128x128 3,577; chk4_24x24 109; chk4_24x8 57; chk8_24x24 56; chk4_24x24_C444 109; chk8_64x64 252; tiles2_72x72_chk4 1,031; tiles2_176x144 16,419; obs512_bars 627; obs512_flat 98; obs512_blocks 2,273; grid128x128 11,210; rest64 3,232; ctrl_lossless24x24 700; ctrl_grid24x24_C420p10 138.
- Gates: Release CTest 25/25 in 337.40 s (`ctest_release_p3_9c.log`); Debug ASan CTest 25/25 in 2260.41 s (`ctest_asan_p3_9c.log`; pre-existing `golden_gen` link errors `golden_a3w` `IMPLIES` remain in `asan_build_p3_9c.log`, ctest rc 0); GATE unchanged (`out_gate_p3_9c.txt` 920,796 B / 442 lines sha 6156095278..., diff 0; `gate_after_p3_9c.txt`); FATE PASS 32 / FAIL 0 (`fate_after_p3_9c.log`); conformance matrix PASS 72 / FAIL 0 / SKIP 0 (`conformance_matrix_p3_9c.log`; doc regenerated, 3 lines changed: the two re-baselined 8-bit lossy keyframe artifacts' byte sizes and recon); proof part 3 936 cases / 576.4 s (`size3_run_p3_9c.log`), part 4 1,392 cases / 861.4 s (`size4_run_p3_9c.log`), 0 failures; legacy probes 16/16 ALL_OK (`probes_after_p3_9c.log`); GM/IFS probes 42/30/22/5 ALL_OK (`probe_ldp_gm*_after_p3_9c.log`).

Limits at P3-9c: the transform-depth search runs on the 8-bit lossy generic keyframe grid leaves - full 64x64 leaves (P3-9b) and all 16x16/8x8 leaves (P3-9c); partial edge 64x64 blocks stay at depth 0 (`get_start_end_tx_depth`). The luma mode/angle is the depth-0 winner for each leaf size (named heuristic; not a joint mode+depth re-search), chroma is independent of the luma depth, and the coefficient-bit estimate keeps the fixed zero skip/dc-sign contexts. HBD keyframe leaves remain TX_MODE_LARGEST / depth 0; non-reduced tx sets, the ssim/ac_bias/update_skip_ctx arms and the full reference-shaped HBD full-RD low-delay P decision remain open.
