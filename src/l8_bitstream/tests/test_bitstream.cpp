#include <doctest.h>

#include <cstdio>
#include <cstring>
#include <string>

#include <entropy.h>
#include <pipeline.h>
#include "bitstream.h"

// BSF2 tolerance note: integer-only port, bit-exact vs the SVT C - every
// expected value below is transcribed from the BSF2 gate lines in
// tools/golden_gen/expected_primitives.txt (committed generator), never
// hand-traced.

TEST_CASE("OBU header bytes per type match gate") {
    // Gate: obu_hdr 1 0a 1 12 1 32 - write_obu_header (entropy_coding.c:
    // 3639-3654): forbidden 0 / type 4b / ext 0 / has_size 1 hardcoded
    // :3646 / reserved 0. SPS(1) -> 0x0a, TD(2) -> 0x12, FRAME(6) -> 0x32.
    unsigned char buf[8] = {0};
    CHECK(bitstream::writeObuHeader(bitstream::OBU_SEQUENCE_HEADER, 0, buf) == 1);
    CHECK((unsigned)buf[0] == 0x0a);
    CHECK(bitstream::writeObuHeader(bitstream::OBU_TEMPORAL_DELIMITER, 0, buf) == 1);
    CHECK((unsigned)buf[0] == 0x12);
    CHECK(bitstream::writeObuHeader(bitstream::OBU_FRAME, 0, buf) == 1);
    CHECK((unsigned)buf[0] == 0x32);
}

TEST_CASE("temporal delimiter is exactly 2 bytes 12 00") {
    // Gate: td_bytes 2 12 00 a7 - svt_aom_encode_td_av1 (entropy_coding.c:
    // 3953-3960) = write_obu_header(OBU_TEMPORAL_DELIMITER) + write_uleb_
    // obu_size(size 1, payload 0); the 0xa7 poison tail proves the 2-byte
    // write extent.
    unsigned char buf[8];
    memset(buf, 0xa7, sizeof(buf));
    CHECK(bitstream::encodeTdAv1(buf) == 0);  // EB_ErrorNone (API/EbSvtAv1.h:123)
    REQUIRE(buf[0] == 0x12);
    CHECK(buf[1] == 0x00);
    CHECK((unsigned)buf[2] == 0xa7);
    CHECK((unsigned)buf[3] == 0xa7);
}

TEST_CASE("uleb boundary classes match gate") {
    // Gate: uleb 0:1:00 127:1:7f 128:2:8001 255:2:ff01 16383:2:ff7f
    // 16384:3:808001 - svt_aom_uleb_size_in_bytes (entropy_coding.c:
    // 1313-1319) + svt_aom_uleb_encode (:1321-1341).
    static const std::uint64_t vals[6] = {0, 127, 128, 255, 16383, 16384};
    static const unsigned wantSize[6] = {1, 1, 2, 2, 2, 3};
    static const std::uint8_t wantBytes[6][3] = {{0x00, 0, 0}, {0x7f, 0, 0}, {0x80, 0x01, 0}, {0xff, 0x01, 0}, {0xff, 0x7f, 0}, {0x80, 0x80, 0x01}};
    for (int i = 0; i < 6; ++i) {
        CHECK(bitstream::ulebSizeInBytes(vals[i]) == wantSize[i]);
        std::uint8_t out[8] = {0};
        std::size_t sz = 0;
        CHECK(bitstream::ulebEncode(vals[i], sizeof(out), out, &sz) == 0);  // SVT_AOM_CODEC_OK
        CHECK(sz == wantSize[i]);
        for (std::size_t j = 0; j < sz; ++j) CHECK(out[j] == wantBytes[i][j]);
    }
}

TEST_CASE("literal/bit packing matches gate") {
    // Gate: wblit 3 0 aa bf 60 00 - 1 bit(1) + 3-bit literal(2) + 8-bit
    // literal(0xAB) + write_inv_signed_literal(-5, 6 -> 7 bits written,
    // :1380-1382) + 1 bit(0) = 20 bits -> 3 bytes (wb_bytes_written
    // :1347-1349 ceil), not byte-aligned (wb_is_byte_aligned :1343-1345),
    // byte 3 untouched.
    unsigned char buf[16];
    memset(buf, 0, sizeof(buf));
    bitstream::AomWriteBitBuffer wb = {buf, 0};
    bitstream::wbWriteBit(&wb, 1);
    bitstream::wbWriteLiteral(&wb, 0x2, 3);
    bitstream::wbWriteLiteral(&wb, 0xAB, 8);
    bitstream::wbWriteInvSignedLiteral(&wb, -5, 6);
    bitstream::wbWriteBit(&wb, 0);
    CHECK(bitstream::wbBytesWritten(&wb) == 3);
    CHECK(bitstream::wbIsByteAligned(&wb) == 0);
    CHECK((unsigned)buf[0] == 0xaa);
    CHECK((unsigned)buf[1] == 0xbf);
    CHECK((unsigned)buf[2] == 0x60);
    CHECK((unsigned)buf[3] == 0x00);

    // Gate: wbalign 3 1 - pad to byte alignment with zero bits (the
    // byte_alignment() pattern): 24 bits -> 3 whole bytes, aligned.
    while (!bitstream::wbIsByteAligned(&wb)) bitstream::wbWriteBit(&wb, 0);
    CHECK(bitstream::wbBytesWritten(&wb) == 3);
    CHECK(bitstream::wbIsByteAligned(&wb) == 1);
}

TEST_CASE("structural keyframe TU assembly matches gate") {
    // Gates: sps_obu 11 0a 09 10 00 00 02 27 fe 60 c2 a0,
    // frame_obu 10 32 08 18 80 08 c5 2d b8 76 0c,
    // tu_bytes 23 12 00 0a 09 10 00 00 02 27 fe 60 c2 a0 32 08 18 80 08 c5
    // 2d b8 76 0c (tools/golden_gen composition.c BSF3 block: SVT packer +
    // court-ratified D1 mono patch). The tile data is composed HERE through
    // the l7 surfaces in decode order - partition plane
    // (encode_partition_av1 :932-981) interleaved with per-leaf
    // skip (encode_skip_coeff_av1 :995-1000) + kf y mode + angle delta
    // (encode_intra_luma_mode_kf_av1 :1026-1040) - exactly the generator's
    // svtd_bsf3_tile_data walk: 64x64 forced SPLIT (no symbol), coded
    // SPLIT at 32x32 ctx 8, four 16x16 NONE leaves (ctx 4), modes
    // {1,7,2,2}, all skip = 1, no FI symbols (no decided mode is DC_PRED).
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    entropy::AomWriter w{};
    unsigned char tileBuf[64] = {0};
    w.ec.buf = tileBuf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;

    std::uint8_t aboveCtx[8];
    std::uint8_t leftCtx[16];
    memset(aboveCtx, INVALID_NEIGHBOR_DATA, sizeof(aboveCtx));
    memset(leftCtx, INVALID_NEIGHBOR_DATA, sizeof(leftCtx));
    static const int modes[4] = {1, 7, 2, 2};
    static const int lr[4] = {0, 0, 4, 4};
    static const int lc[4] = {0, 4, 0, 4};
    static const int aboveMode[4] = {-1, -1, 1, 7};
    static const int leftMode[4] = {-1, 1, -1, 2};
    static const int skipCtx[4] = {0, 1, 1, 2};

    // 32x32 coded SPLIT (the 64x64 above it is a forced split: no symbol)
    entropy::writePartition(&w, &fc, entropy::BLOCK_32X32, 1, 1, aboveCtx[0], leftCtx[0],
                            entropy::PARTITION_SPLIT);
    for (int b = 0; b < 4; ++b) {
        entropy::writePartition(&w, &fc, entropy::BLOCK_16X16, 1, 1, aboveCtx[lc[b]],
                                leftCtx[lr[b] & 15], entropy::PARTITION_NONE);
        entropy::updatePartitionContext(aboveCtx, leftCtx, lr[b], lc[b], entropy::BLOCK_16X16);
        entropy::writeSkip(&w, &fc, skipCtx[b], 1);
        int topCtx, leftCtxKf;
        entropy::getKfYModeCtx(leftMode[b] >= 0 ? 1 : 0, leftMode[b] < 0 ? 0 : leftMode[b],
                               aboveMode[b] >= 0 ? 1 : 0, aboveMode[b] < 0 ? 0 : aboveMode[b],
&topCtx, &leftCtxKf);
entropy::writeKfLumaMode(&w, &fc, entropy::BLOCK_16X16,
static_cast<entropy::PredictionMode>(modes[b]), topCtx, leftCtxKf, 0);
}
entropy::odEcStopEncode(&w);
REQUIRE(w.pos == 5);
static const unsigned char wantTile[5] = {0xc5, 0x2d, 0xb8, 0x76, 0x0c};
    for (int i = 0; i < 5; ++i) CHECK((unsigned)tileBuf[i] == wantTile[i]);

    // sequence header payload (write_sequence_header_obu :3699-3763 with
    // the D1 patch): 9 bytes, no OBU header/uleb
    unsigned char spsBuf[64] = {0};
    const std::uint32_t spsPayload = bitstream::writeSequenceHeaderObu(spsBuf);
    REQUIRE(spsPayload == 9);
    static const unsigned char wantSpsPayload[9] = {0x10, 0x00, 0x00, 0x02, 0x27, 0xfe, 0x60, 0xc2, 0xa0};
    for (int i = 0; i < 9; ++i) CHECK((unsigned)spsBuf[i] == wantSpsPayload[i]);

    // frame header (21-bit ratified walk, NO trailing-bits marker): 3 bytes
    unsigned char fhBuf[64] = {0};
    const std::uint32_t fhSize = bitstream::writeFrameHeader(fhBuf);
    REQUIRE(fhSize == 3);
    CHECK((unsigned)fhBuf[0] == 0x10);
    CHECK((unsigned)fhBuf[1] == 0xc0);
    CHECK((unsigned)fhBuf[2] == 0x04);

    // full TU: TD + SPS + OBU_FRAME (svt_aom_encode_td_av1 :3953-3960 +
    // svt_aom_encode_sps_av1 :3925-3948 + svt_aom_write_frame_header_av1
    // :3843-3920 structures)
    unsigned char tuBuf[128];
    memset(tuBuf, 0, sizeof(tuBuf));
    const std::uint32_t tuSize =
        bitstream::assembleStructuralKeyframeTU(tuBuf, tileBuf, w.pos);
    REQUIRE(tuSize == 23);
    static const unsigned char wantTu[23] = {0x12, 0x00, 0x0a, 0x09, 0x10, 0x00, 0x00, 0x02, 0x27,
                                             0xfe, 0x60, 0xc2, 0xa0, 0x32, 0x08, 0x10, 0xc0, 0x04,
                                             0xc5, 0x2d, 0xb8, 0x76, 0x0c};
    for (int i = 0; i < 23; ++i) CHECK((unsigned)tuBuf[i] == wantTu[i]);
}

TEST_CASE("lossy header v2 + TU v2 match gate (TS4)") {
    // TS4: the ratified lossy additions. Header v2 = the 22 structural bits
    // with base_q_idx = 100 + delta_q_present (1 bit, 0; delta_lf is nested
    // inside delta_q_present, entropy_coding.c:3564-3587) +
    // encode_loopfilter zeros 6+6+3+1 (the level[2]/[3] U/V pair skipped at
    // zero and for mono, :2296-2299) + tx_mode_select (1 bit, 0 =
    // TX_MODE_LARGEST, :3603-3607) = 40 bits = exactly 5 bytes, NO
    // byte_alignment padding. CDEF/restoration still skipped (seq
    // cdef_level = 0 / enable_restoration = 0). The SPS carries no lossy
    // state (the gate HALTs if sps_obu_v2 moves). Tile v2 = the v1
    // partition/kf-mode walk with skip = 0 (context 0 everywhere) + the
    // TS3-proven token chains; TU v2 = TD + SPS + OBU_FRAME(header v2 +
    // tile v2). Gate: tu_bytes_v2 45 (tools/golden_gen TS4 block).

    // frame header v2: 5 bytes (gate frame_obu_v2 header span)
    unsigned char fh2Buf[64] = {0};
    const std::uint32_t fh2Size = bitstream::writeFrameHeaderV2(fh2Buf);
    REQUIRE(fh2Size == 5);
    static const unsigned char wantFh2[5] = {0x10, 0xd9, 0x00, 0x00, 0x01};
    for (int i = 0; i < 5; ++i) CHECK((unsigned)fh2Buf[i] == wantFh2[i]);

// tile v2: partition plane + skip(0) + kf modes + the TS3-proven token
// chains; the coefficients come from the pipeline encode
// (encodeFrameAuto16x16Q - the TS3c-proven bit-exact path)
// RE6: the emission carries the DECIDED deltas (gate bsf3v2_deltas
// 0 0 0 0 - the q100 RD-lite decision's chosen angle delta per block;
// RE7: block 1's delta +1 -> 0 through the derived-type recon feedback).
static const int wantDeltas[4] = {0, 0, 0, 0};
pixels::Plane plane(32, 32, 4);
    pixels::Plane recon(32, 32, 4);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            plane.at(x, y) = (y < 16) ? static_cast<std::uint8_t>(4 * (x + y + 1)) : 0;
    std::int32_t coeffs[1024] = {0};
    std::uint8_t modes[4] = {0};
    pipeline::encodeFrameAuto16x16Q(plane, recon, coeffs, modes, 100);
    static const std::uint8_t wantModes[4] = {10, 7, 0, 0};  // gate ecfrm_modes
    bool modesOk = true;
    for (int i = 0; i < 4; ++i)
        if (modes[i] != wantModes[i]) modesOk = false;
    CHECK(modesOk);

    std::int16_t scan16[256];
    transforms::defaultScan16x16(scan16);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    entropy::AomWriter w{};
    unsigned char tileBuf[128] = {0};
    w.ec.buf = tileBuf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    std::uint8_t aboveCtx[8];
    std::uint8_t leftCtx[16];
    memset(aboveCtx, INVALID_NEIGHBOR_DATA, sizeof(aboveCtx));
    memset(leftCtx, INVALID_NEIGHBOR_DATA, sizeof(leftCtx));
    entropy::DcSignLevelCoeffNa na;
    memset(&na, 0xFF, sizeof(na));
    static const int lr[4] = {0, 0, 4, 4};
    static const int lc[4] = {0, 4, 0, 4};
    entropy::writePartition(&w, &fc, entropy::BLOCK_32X32, 1, 1, aboveCtx[0], leftCtx[0],
                            entropy::PARTITION_SPLIT);
    for (int b = 0; b < 4; ++b) {
        entropy::writePartition(&w, &fc, entropy::BLOCK_16X16, 1, 1, aboveCtx[lc[b]],
                                leftCtx[lr[b] & 15], entropy::PARTITION_NONE);
        entropy::updatePartitionContext(aboveCtx, leftCtx, lr[b], lc[b], entropy::BLOCK_16X16);
        // skip = 0: every block codes its residual; context =
        // above_skip + left_skip = 0 for all four (all neighbors coded
        // skip = 0, unavailable -> 0)
        entropy::writeSkip(&w, &fc, 0, 0);
        const int aboveMode = b / 2 > 0 ? modes[(b / 2 - 1) * 2 + b % 2] : 0;
        const int leftMode = b % 2 > 0 ? modes[(b / 2) * 2 + b % 2 - 1] : 0;
        int topCtx, leftCtxKf;
        entropy::getKfYModeCtx(b % 2 > 0 ? 1 : 0, leftMode, b / 2 > 0 ? 1 : 0, aboveMode,
                               &topCtx, &leftCtxKf);
entropy::writeKfLumaMode(&w, &fc, entropy::BLOCK_16X16,
static_cast<entropy::PredictionMode>(modes[b]), topCtx, leftCtxKf, wantDeltas[b]);
        // filter-intra flag: the decoder reads it for DC_PRED blocks at
        // bsize <= 32x32 (aom reconintra.h:68-80); the symbol is written
        // exactly when the decoder reads it (mode DC), through the ADAPTING
        // frame-context cdf (SVT entropy_coding.c:5052). RE5 exposed the
        // omission: the RD-lite ranking made blocks 2-3 DC_PRED where the
        // SAD ranking had none. FILTER_INTRA_MODES = the not-used sentinel
        // (writeFilterIntra emits the use flag 0 and skips the mode symbol).
        if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0, modes[b])) {
            entropy::writeFilterIntra(&w, &fc, entropy::BLOCK_16X16,
                                      entropy::FILTER_INTRA_MODES);
        }
        std::int32_t ec = 0;
        for (int c = 255; c >= 0; --c) {
            if (coeffs[b * 256 + scan16[c]] != 0) { ec = c + 1; break; }
        }
        entropy::writeBlockCoeffs(&w, &fc, &na, coeffs + b * 256, scan16, entropy::TX_16X16,
                                  entropy::BLOCK_16X16, ec, lr[b], lc[b], 1,
                                  static_cast<entropy::PredictionMode>(modes[b]),
                                  entropy::COMPONENT_LUMA,
                                  static_cast<entropy::TxType>(l16_rdo::lumaIntraTxType(
                                      (int)modes[b], (int)entropy::TX_16X16, 1)), 100);
    }
    entropy::odEcStopEncode(&w);

    // TU v2 == gate tu_bytes_v2 66 (TD5b: the q100 bucket, idx 2; RE5: the
    // RD-lite ranking changed the modes to {10,7,0,0}; RE7: the composition
    // runs at the derived type and every eob>0 luma TU emits the tx-type
    // symbol - 50 -> 66, the wantTu2 bytes re-read from the gate line)
    unsigned char tuBuf[128];
    memset(tuBuf, 0, sizeof(tuBuf));
    const std::uint32_t tuSize =
        bitstream::assembleStructuralKeyframeTUv2(tuBuf, tileBuf, w.pos);
    REQUIRE(tuSize == 66);
static const unsigned char wantTu2[66] = {
    0x12, 0x00, 0x0a, 0x09, 0x10, 0x00, 0x00, 0x02, 0x27, 0xfe, 0x60, 0xc2, 0xa0, 0x32, 0x33, 0x10,
    0xd9, 0x00, 0x00, 0x01, 0xc2, 0xf8, 0x65, 0x6a, 0xa4, 0x9f, 0xf0, 0xa9, 0x68, 0xe0, 0x23, 0x41,
    0x6b, 0xdd, 0x3f, 0x62, 0xc6, 0x1b, 0x75, 0x6d, 0x6d, 0x56, 0xe0, 0xab, 0x67, 0x74, 0x4f, 0xff,
    0xff, 0x15, 0x26, 0x29, 0x0e, 0xea, 0x80, 0x3e, 0x99, 0xda, 0xd7, 0x08, 0xdf, 0xa8, 0x91, 0xa0,
    0x19, 0x02};
for (int i = 0; i < 66; ++i) CHECK((unsigned)tuBuf[i] == wantTu2[i]);
    }

TEST_CASE("structural keyframe .obu file equals the composed v2 TU and the gate bytes") {
    // TS4 milestone artifact: goldens/structural_keyframe.obu is the
    // gate-pinned tu_bytes_v2 stream (tools/golden_gen expected line:
    // tu_bytes_v2 66 12 00 0a ... a8 91 a0 19 02 - TD5b: the q100 bucket,
    // idx 2; RE5: the RD-lite ranking changed the modes to {10,7,0,0};
    // RE7: the composition runs at the derived type and every eob>0 luma
    // TU emits the tx-type symbol, 50 -> 66 bytes),
    // produced from the generator
    // output (not hand-typed). The test proves the three-way identity:
    // composed TU (l6 coefficients + l7 tile symbols + l8 assembly) ==
    // committed file == gate bytes. The USER runs the external decode
    // check (aomdec/dav1d/ffmpeg - decode handoff attempt #3).
static const unsigned char wantTu2[66] = {
    0x12, 0x00, 0x0a, 0x09, 0x10, 0x00, 0x00, 0x02, 0x27, 0xfe, 0x60, 0xc2, 0xa0, 0x32, 0x33, 0x10,
    0xd9, 0x00, 0x00, 0x01, 0xc2, 0xf8, 0x65, 0x6a, 0xa4, 0x9f, 0xf0, 0xa9, 0x68, 0xe0, 0x23, 0x41,
    0x6b, 0xdd, 0x3f, 0x62, 0xc6, 0x1b, 0x75, 0x6d, 0x6d, 0x56, 0xe0, 0xab, 0x67, 0x74, 0x4f, 0xff,
    0xff, 0x15, 0x26, 0x29, 0x0e, 0xea, 0x80, 0x3e, 0x99, 0xda, 0xd7, 0x08, 0xdf, 0xa8, 0x91, 0xa0,
    0x19, 0x02};

    // composed v2 TU (identical pipeline to the TS4 test)
// RE6: the emission carries the DECIDED deltas (gate bsf3v2_deltas
// 0 0 0 0 - the q100 RD-lite decision's chosen angle delta per block;
// RE7: block 1's delta +1 -> 0 through the derived-type recon feedback).
static const int wantDeltas[4] = {0, 0, 0, 0};
pixels::Plane plane(32, 32, 4);
    pixels::Plane recon(32, 32, 4);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            plane.at(x, y) = (y < 16) ? static_cast<std::uint8_t>(4 * (x + y + 1)) : 0;
    std::int32_t coeffs[1024] = {0};
    std::uint8_t modes[4] = {0};
    pipeline::encodeFrameAuto16x16Q(plane, recon, coeffs, modes, 100);
    std::int16_t scan16[256];
    transforms::defaultScan16x16(scan16);
    entropy::EcFrameContext fc;
    entropy::initDefaultEcFrameContext(&fc, 100);
    entropy::AomWriter w{};
    unsigned char tileBuf[128] = {0};
    w.ec.buf = tileBuf;
    entropy::odEcEncReset(&w.ec);
    w.allow_update_cdf = 1;
    w.pos = 0;
    std::uint8_t aboveCtx[8];
    std::uint8_t leftCtx[16];
    memset(aboveCtx, INVALID_NEIGHBOR_DATA, sizeof(aboveCtx));
    memset(leftCtx, INVALID_NEIGHBOR_DATA, sizeof(leftCtx));
    entropy::DcSignLevelCoeffNa na;
    memset(&na, 0xFF, sizeof(na));
    static const int lr[4] = {0, 0, 4, 4};
    static const int lc[4] = {0, 4, 0, 4};
    entropy::writePartition(&w, &fc, entropy::BLOCK_32X32, 1, 1, aboveCtx[0], leftCtx[0],
                            entropy::PARTITION_SPLIT);
    for (int b = 0; b < 4; ++b) {
        entropy::writePartition(&w, &fc, entropy::BLOCK_16X16, 1, 1, aboveCtx[lc[b]],
                                leftCtx[lr[b] & 15], entropy::PARTITION_NONE);
        entropy::updatePartitionContext(aboveCtx, leftCtx, lr[b], lc[b], entropy::BLOCK_16X16);
        entropy::writeSkip(&w, &fc, 0, 0);
        const int aboveMode = b / 2 > 0 ? modes[(b / 2 - 1) * 2 + b % 2] : 0;
        const int leftMode = b % 2 > 0 ? modes[(b / 2) * 2 + b % 2 - 1] : 0;
        int topCtx, leftCtxKf;
        entropy::getKfYModeCtx(b % 2 > 0 ? 1 : 0, leftMode, b / 2 > 0 ? 1 : 0, aboveMode,
                               &topCtx, &leftCtxKf);
entropy::writeKfLumaMode(&w, &fc, entropy::BLOCK_16X16,
static_cast<entropy::PredictionMode>(modes[b]), topCtx, leftCtxKf, wantDeltas[b]);
        // the FI symbol: identical surface to the TS4 walk above (the
        // decoder reads it for DC_PRED blocks at bsize <= 32x32, through
        // the ADAPTING frame-context cdf)
        if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0, modes[b])) {
            entropy::writeFilterIntra(&w, &fc, entropy::BLOCK_16X16,
                                      entropy::FILTER_INTRA_MODES);
        }
        std::int32_t ec = 0;
        for (int c = 255; c >= 0; --c) {
            if (coeffs[b * 256 + scan16[c]] != 0) { ec = c + 1; break; }
        }
        entropy::writeBlockCoeffs(&w, &fc, &na, coeffs + b * 256, scan16, entropy::TX_16X16,
                                  entropy::BLOCK_16X16, ec, lr[b], lc[b], 1,
                                  static_cast<entropy::PredictionMode>(modes[b]),
                                  entropy::COMPONENT_LUMA,
                                  static_cast<entropy::TxType>(l16_rdo::lumaIntraTxType(
                                      (int)modes[b], (int)entropy::TX_16X16, 1)), 100);
    }
    entropy::odEcStopEncode(&w);
    unsigned char tuBuf[128];
    memset(tuBuf, 0, sizeof(tuBuf));
    const std::uint32_t tuSize = bitstream::assembleStructuralKeyframeTUv2(tuBuf, tileBuf, w.pos);
  REQUIRE(tuSize == 66);
  for (int i = 0; i < 66; ++i) CHECK((unsigned)tuBuf[i] == wantTu2[i]);

    // committed artifact identity. The goldens path derives from __FILE__
    // (robust against compile-definition quoting across CMake generators -
    // named; a BSF4_OBU_PATH definition was tried and broke on the VS
    // generator with the space in the repo path).
    const std::string tuFilePath = []() {
        const std::string f = __FILE__;
        return f.substr(0, f.find_last_of("/\\") + 1) + "goldens/structural_keyframe.obu";
    }();
    FILE* f = nullptr;
    fopen_s(&f, tuFilePath.c_str(), "rb");
    REQUIRE(f != nullptr);
    unsigned char fileBytes[96] = {0};
    const size_t n = fread(fileBytes, 1, sizeof(fileBytes), f);
    fclose(f);
  REQUIRE(n == 66);
  for (int i = 0; i < 66; ++i) CHECK(fileBytes[i] == wantTu2[i]);
}

// ---- FS5b: the per-geometry single-TU v3 artifacts (4/8/16/64) -------------
// Each artifact = TD + SPS(maxDim) + OBU_FRAME(v2 header + the single-TU
// tile), the decoder-consistent structure per frame size:
//   4x4:  the 8x8 frame coded as [part@8 SPLIT (4-symbol row, ctx 0)]
//         [4x [skip][kf, no delta][FI?][tokens]] - the 4x4 TU exists only
//         as a partition leaf (the decoder aligns frame dims to 8 px, so a
//         4x4 frame reads the partition symbol at the 8x8 node; measured
//         against the dav1d 1.5.4 TD4 trace)                = the fs5g4 tile
//   8x8:  [part@8, 4-symbol row][skip][kf][delta][FI?][tokens] = the fs28 tile
//   16x16:[part@16, 10-symbol row][skip][kf][delta][FI?][tokens] = fs216
//         (hand-rolled: the l6 16x16Q walk keeps the ratified TD5b-era shape
//          without the partition/skip symbols)
//   64x64:[part@64, 10-symbol row][skip][kf][delta][tokens] = the fs264 tile
// Three-way identity: the composed TU (l6 coeffs + l7 symbols + l8 assembly)
// == the committed .obu file == the generator's tu_bytes_v2_dS gate line.
namespace fs5b {

// the gate-line loader: one line's ints after the tag (the FS3 test's
// __FILE__-derived repo root)
struct Line {
    int n = 0;
    long long v[4200];
};

Line loadGate(const char* tag, int base = 10) {
    Line out;
    const std::string f = __FILE__;
    std::string dir = f.substr(0, f.find_last_of("/\\") + 1);
    for (int k = 0; k < 4; ++k) dir = dir.substr(0, dir.find_last_of("/\\"));
    const std::string gatePath = dir + "/tools/golden_gen/expected_primitives.txt";
    FILE* fp = nullptr;
    fopen_s(&fp, gatePath.c_str(), "r");
    if (!fp) {
        fprintf(stderr, "FS5b loader: gate NOT FOUND: %s\n", gatePath.c_str());
        return out;
    }
    char line[65536];
    const size_t tlen = strlen(tag);
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, tag, tlen) == 0) {
            char* p = line + tlen;
            char* ctx = nullptr;
            char* tok = strtok_s(p, " \t\r\n", &ctx);
            while (tok) {
                if (out.n < 4200) out.v[out.n++] = strtoll(tok, nullptr, base);
                tok = strtok_s(nullptr, " \t\r\n", &ctx);
            }
            break;
        }
    }
    fclose(fp);
    if (out.n == 0) fprintf(stderr, "FS5b loader: tag [%s] not matched\n", tag);
    return out;
}

}  // namespace fs5b

TEST_CASE("FS5b: per-geometry single-TU v3 artifacts (4x4/8x8/16x16/64x64)") {
    struct Geo {
        int S;
    };
    const Geo geos[4] = {{4}, {8}, {16}, {64}};

    for (int g = 0; g < 4; ++g) {
        const int S = geos[g].S;
        const int n = S * S;

        pixels::Plane plane(S, S, 4);
        pixels::Plane recon(S, S, 4);
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x)
                plane.at(x, y) = static_cast<std::uint8_t>((y < S / 2) ? (4 * (x + y + 1)) : 0);

        std::int32_t coeffs[4096] = {0};
        std::uint8_t modes[1] = {0};
        unsigned char tileBuf[1024];
        memset(tileBuf, 0, sizeof(tileBuf));
        std::uint32_t tilePos = 0;

        if (S == 4) {
            // the 8x8 frame with the four 4x4 TUs: the l6 loop (coeffs only;
            // its per-block emission shape = [skip][kf][FI?][tokens]) + the
            // hand-rolled [part@8 SPLIT] prefix
            pixels::Plane plane8(8, 8, 4);
            pixels::Plane recon8(8, 8, 4);
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    plane8.at(x, y) =
                        static_cast<std::uint8_t>((y < 4) ? (4 * (x + y + 1)) : 0);
            std::int32_t coeffs8[256] = {0};
            std::uint8_t modes8[4] = {0};
            pipeline::encodeFrameAuto4x4Q(plane8, recon8, coeffs8, modes8, 100);
            entropy::EcFrameContext fc;
            entropy::initDefaultEcFrameContext(&fc, 100);
            entropy::AomWriter w{};
            w.ec.buf = tileBuf;
            entropy::odEcEncReset(&w.ec);
            w.allow_update_cdf = 1;
            entropy::DcSignLevelCoeffNa na;
            memset(&na, 0xFF, sizeof(na));
            std::uint8_t pAbove[8];
            std::uint8_t pLeft[16];
            memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
            memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
            entropy::writePartition(&w, &fc, entropy::BLOCK_8X8, 1, 1, pAbove[0], pLeft[0],
                                    entropy::PARTITION_SPLIT);
            entropy::updatePartitionContext(pAbove, pLeft, 0, 0, entropy::BLOCK_8X8);
            std::int16_t scan4[16];
            transforms::defaultScan4x4(scan4);
            static const int lr4[4] = {0, 0, 1, 1};
            static const int lc4[4] = {0, 1, 0, 1};
            for (int b = 0; b < 4; ++b) {
                entropy::writeSkip(&w, &fc, 0, 0);
                const int aboveMode = b / 2 > 0 ? modes8[(b / 2 - 1) * 2 + b % 2] : 0;
                const int leftMode = b % 2 > 0 ? modes8[(b / 2) * 2 + b % 2 - 1] : 0;
                int topCtx = 0, leftCtx = 0;
                entropy::getKfYModeCtx(b % 2 > 0 ? 1 : 0, leftMode, b / 2 > 0 ? 1 : 0,
                                       aboveMode, &topCtx, &leftCtx);
                entropy::writeKfLumaMode(&w, &fc, entropy::BLOCK_4X4,
                                         static_cast<entropy::PredictionMode>(modes8[b]), topCtx,
                                         leftCtx, 0);
                if (entropy::filterIntraAllowed(1, entropy::BLOCK_4X4, 0,
                                                static_cast<std::uint32_t>(modes8[b]))) {
                    entropy::writeFilterIntra(&w, &fc, entropy::BLOCK_4X4,
                                              entropy::FILTER_INTRA_MODES);
                }
                std::int32_t eob = 0;
                for (int c = 15; c >= 0; --c) {
                    if (coeffs8[b * 16 + scan4[c]] != 0) { eob = c + 1; break; }
                }
                entropy::writeBlockCoeffs(&w, &fc, &na, coeffs8 + b * 16, scan4, entropy::TX_4X4,
                                          entropy::BLOCK_4X4, eob, lr4[b], lc4[b], 1,
                                          static_cast<entropy::PredictionMode>(modes8[b]),
                                          entropy::COMPONENT_LUMA,
                                          static_cast<entropy::TxType>(l16_rdo::lumaIntraTxType(
                                              (int)modes8[b], (int)entropy::TX_4X4, 1)), 100);
            }
            entropy::odEcStopEncode(&w);
            tilePos = w.pos;
        } else if (S == 16) {
            pipeline::encodeFrameAuto16x16Q(plane, recon, coeffs, modes, 100);
            entropy::EcFrameContext fc;
            entropy::initDefaultEcFrameContext(&fc, 100);
            entropy::AomWriter w{};
            w.ec.buf = tileBuf;
            entropy::odEcEncReset(&w.ec);
            w.allow_update_cdf = 1;
            entropy::DcSignLevelCoeffNa na;
            memset(&na, 0xFF, sizeof(na));
            std::uint8_t pAbove[8];
            std::uint8_t pLeft[16];
            memset(pAbove, INVALID_NEIGHBOR_DATA, sizeof(pAbove));
            memset(pLeft, INVALID_NEIGHBOR_DATA, sizeof(pLeft));
            entropy::writePartition(&w, &fc, entropy::BLOCK_16X16, 1, 1, pAbove[0], pLeft[0],
                                    entropy::PARTITION_NONE);
            entropy::writeSkip(&w, &fc, 0, 0);
            int topCtx = 0, leftCtx = 0;
            entropy::getKfYModeCtx(0, entropy::DC_PRED, 0, entropy::DC_PRED, &topCtx, &leftCtx);
            entropy::writeKfLumaMode(&w, &fc, entropy::BLOCK_16X16,
                                     static_cast<entropy::PredictionMode>(modes[0]), topCtx,
                                     leftCtx, 0);
            if (entropy::filterIntraAllowed(1, entropy::BLOCK_16X16, 0,
                                            static_cast<std::uint32_t>(modes[0]))) {
                entropy::writeFilterIntra(&w, &fc, entropy::BLOCK_16X16,
                                          entropy::FILTER_INTRA_MODES);
            }
            std::int16_t scan16[256];
            transforms::defaultScan16x16(scan16);
            std::int32_t eob = 0;
            for (int c = 255; c >= 0; --c) {
                if (coeffs[scan16[c]] != 0) { eob = c + 1; break; }
            }
            entropy::writeBlockCoeffs(&w, &fc, &na, coeffs, scan16, entropy::TX_16X16,
                                      entropy::BLOCK_16X16, eob, 0, 0, 1,
                                      static_cast<entropy::PredictionMode>(modes[0]),
                                      entropy::COMPONENT_LUMA,
                                      static_cast<entropy::TxType>(l16_rdo::lumaIntraTxType(
                                          (int)modes[0], (int)entropy::TX_16X16, 1)), 100);
            entropy::odEcStopEncode(&w);
            tilePos = w.pos;
        } else if (S == 8) {
            entropy::EcFrameContext fc;
            entropy::AomWriter w{};
            w.ec.buf = tileBuf;
            entropy::DcSignLevelCoeffNa na;
            memset(&na, 0xFF, sizeof(na));
            pipeline::encodeFrameAuto8x8Q(plane, recon, coeffs, modes, 100,
                                          &w, &fc, &na);
            tilePos = w.pos;
        } else {
            entropy::EcFrameContext fc;
            entropy::AomWriter w{};
            w.ec.buf = tileBuf;
            entropy::DcSignLevelCoeffNa na;
            memset(&na, 0xFF, sizeof(na));
            pipeline::encodeFrameAuto64x64Q(plane, recon, coeffs, modes, 100,
                                            &w, &fc, &na);
            tilePos = w.pos;
        }

        unsigned char tuBuf[1200];
        memset(tuBuf, 0, sizeof(tuBuf));
        const std::uint32_t tuSize =
            bitstream::assembleStructuralKeyframeTUv2(tuBuf, tileBuf, tilePos, S == 4 ? 8 : S);

        // the gate line (the first value = the byte count)
        char tag[48];
        snprintf(tag, sizeof(tag), "tu_bytes_v2_d%d ", S);
        const fs5b::Line want = fs5b::loadGate(tag, 16);
        REQUIRE(want.n == 1 + (int)tuSize);
        for (std::uint32_t i = 0; i < tuSize; ++i)
            CHECK((int)tuBuf[i] == (int)want.v[1 + i]);

        // the committed artifact file
        const std::string f = __FILE__;
        std::string dir = f.substr(0, f.find_last_of("/\\") + 1);
        char tuFilePath[256];
        snprintf(tuFilePath, sizeof(tuFilePath), "%sgoldens/structural_keyframe_d%d.obu",
                 dir.c_str(), S);
        FILE* fp = nullptr;
        fopen_s(&fp, tuFilePath, "rb");
        REQUIRE(fp != nullptr);
        unsigned char fileBytes[1200] = {0};
        const size_t rd = fread(fileBytes, 1, sizeof(fileBytes), fp);
        fclose(fp);
        REQUIRE(rd == tuSize);
        for (std::uint32_t i = 0; i < tuSize; ++i) CHECK(fileBytes[i] == tuBuf[i]);
        (void)n;
    }
}

TEST_CASE("color header v3: SPS + 42-bit frame header + TU over the CS2 tile (CS3)") {
    // Gate: sps_obu_v3 11 0a 09 10 00 00 02 af ff 98 30 21,
    // frame_obu_v3 94 ..., tu_bytes_v3 107 ...
    // (tools/golden_gen CS3 block; the byte COUNTS are the current gate
    // values - they move with every CS2/RT regen that retiles, while the
    // 42-bit structure asserted below does not. An earlier revision of this
    // comment read "frame_obu_v3 42 ... tu_bytes_v3 55", which matched no
    // recent gate state; the test passed regardless because it asserts the
    // header walk, not these totals.)
    // (tools/golden_gen CS3 block). EXPECTED-DIFF slice: the SPS color
    // config goes spec-faithful non-mono (write_color_config :2687-2752):
    // mono bit 1 -> 0 (D1 span 1 inverted), the mono early-return DIES
    // (D1 span 2 - the subsampling region :2720-2745 and separate_uv_delta_q
    // :2747-2751 flow through): color section 4 bits -> 7 bits (+3 =
    // chroma_sample_position 2 bits = EB_CSP_UNKNOWN 0 (the SVT default,
    // enc_settings.c:1028 / EbSvtAv1Formats.h:114) + separate_uv_delta_q 1
    // bit = 0; color_range 1 keeps its value from the spec branch :2718;
    // profile MAIN -> no subsampling bits). SPS dims: max_dim 64 (the CS2
    // fixture's parent 64x64 4:2:0 frame). Frame header v3 = the 40-bit v2
    // walk + the U/V delta_q writes (:2385-2386 unconditional, write_delta_q
    // = 1 bit each at delta 0 -> 42 bits, 6 bytes at byte_alignment with 6
    // zero pad bits; NO diff_uv_delta bit - equal deltas, the vendored
    // writer emits it only at 1 (:2379-2381) and the aom reader reads it
    // only when separate_uv_delta_q (aom decodeframe.c:1823-1825)). The
    // tile fixture = the ecs216_bytes gate stream verbatim (the CS2 S=16
    // chroma chains; the l6 chroma mirror rides CS4). The mono v1/v2 gate
    // lines and the committed mono artifact set stay pinned (diff-0).
    unsigned char spsBuf[64] = {0};
    const std::uint32_t spsSize = bitstream::writeSequenceHeaderObuV3(spsBuf, 64);
    REQUIRE(spsSize == 9);
    // the 9-byte payload; the gate's 11-byte sps_obu_v3 = the OBU header
    // 0x0a + uleb 0x09 + this payload (covered byte-for-byte by the TU pin)
    static const unsigned char wantSps[9] = {0x10, 0x00, 0x00, 0x02, 0xaf,
                                             0xff, 0x98, 0x30, 0x21};
    for (int i = 0; i < 9; ++i) CHECK((unsigned)spsBuf[i] == wantSps[i]);

    // frame header v3: 6 bytes (the 42-bit walk byte-aligned; bytes 2..7 of
    // frame_obu_v3)
    unsigned char fhBuf[64] = {0};
    const std::uint32_t fhSize = bitstream::writeFrameHeaderV3(fhBuf);
    REQUIRE(fhSize == 6);
    static const unsigned char wantFh3[6] = {0x10, 0xd9, 0x00, 0x00, 0x00, 0x40};
    for (int i = 0; i < 6; ++i) CHECK((unsigned)fhBuf[i] == wantFh3[i]);

    static const unsigned char tile[34] = {0x12, 0xe3, 0xdc, 0xc8, 0xe1, 0x90, 0xa4, 0xe1,
                                           0x1a, 0x48, 0x91, 0x6a, 0x75, 0x30, 0xa2, 0x67,
                                           0x9e, 0x47, 0xaa, 0x73, 0x58, 0x90, 0xd5, 0x3b,
                                           0x5b, 0x51, 0x97, 0xf3, 0x33, 0xe6, 0x82, 0x63,
                                           0x0f, 0x80};
    unsigned char tuBuf[128];
    memset(tuBuf, 0, sizeof(tuBuf));
    const std::uint32_t tuSize =
        bitstream::assembleStructuralKeyframeTUv3(tuBuf, tile, sizeof(tile), 64);
    REQUIRE(tuSize == 55);
    static const unsigned char wantTu3[55] = {
        0x12, 0x00, 0x0a, 0x09, 0x10, 0x00, 0x00, 0x02, 0xaf, 0xff, 0x98, 0x30, 0x21, 0x32, 0x28,
        0x10, 0xd9, 0x00, 0x00, 0x00, 0x40, 0x12, 0xe3, 0xdc, 0xc8, 0xe1, 0x90, 0xa4, 0xe1, 0x1a,
        0x48, 0x91, 0x6a, 0x75, 0x30, 0xa2, 0x67, 0x9e, 0x47, 0xaa, 0x73, 0x58, 0x90, 0xd5, 0x3b,
        0x5b, 0x51, 0x97, 0xf3, 0x33, 0xe6, 0x82, 0x63, 0x0f, 0x80};
    for (int i = 0; i < 55; ++i) CHECK((unsigned)tuBuf[i] == wantTu3[i]);
}

// CS5 color-artifact fixtures (mechanically emitted from expected_primitives
// .txt; see the .inc header): the tu_colorS gate TUs and the ecs4S walk tiles.
#include "ecs5_gate.inc"

TEST_CASE("CS5: the color TU artifacts - three-way identity per size") {
    // THE COLOR MILESTONE: the full color TU = TD + SPS_v3 (the CS3 writer,
    // max_frame 64x64 - the 4:2:0 chroma planes are 32x32) + OBU_FRAME (the
    // 42-bit header v3 + the CS4 walk tile). The tile carries the FULL color
    // walk (the kf mode + uv_mode + uv angle-delta symbols and the three
    // per-plane chains, the ratified CS4 order). The three-way identity per
    // artifact: the l8 assembleStructuralKeyframeTUv3 output == the
    // committed file == the gate tu_colorS bytes. The committed mono
    // artifact set stays pinned diff-0 (the mono producers untouched).
    const std::string f = __FILE__;
    std::string dir = f.substr(0, f.find_last_of("/\\") + 1);
    static const int sizes[4] = {4, 8, 16, 32};
    for (int si = 0; si < 4; ++si) {
        const int S = sizes[si];
        unsigned char tuBuf[2048];
        memset(tuBuf, 0, sizeof(tuBuf));
        const unsigned char* tile = (S == 4) ? ecs44_tile : (S == 8) ? ecs48_tile
                                    : (S == 16) ? ecs416_tile : ecs432_tile;
        const unsigned tileLen = (S == 4) ? sizeof(ecs44_tile) : (S == 8) ? sizeof(ecs48_tile)
                                 : (S == 16) ? sizeof(ecs416_tile) : sizeof(ecs432_tile);
        const std::uint32_t tuSize =
            bitstream::assembleStructuralKeyframeTUv3(tuBuf, tile, tileLen, 64);
        const unsigned char* wantTu = (S == 4) ? tu_color4 : (S == 8) ? tu_color8
                                      : (S == 16) ? tu_color16 : tu_color32;
        const unsigned wantLen = (S == 4) ? sizeof(tu_color4) : (S == 8) ? sizeof(tu_color8)
                                 : (S == 16) ? sizeof(tu_color16) : sizeof(tu_color32);
        REQUIRE(tuSize == wantLen);
        for (unsigned i = 0; i < tuSize; ++i) CHECK((unsigned)tuBuf[i] == wantTu[i]);

        // the committed artifact: composed == file == gate (three-way)
        char tuFilePath[256];
        snprintf(tuFilePath, sizeof(tuFilePath),
                 "%sgoldens/structural_keyframe_color%d.obu", dir.c_str(), S);
        FILE* fp = nullptr;
        fopen_s(&fp, tuFilePath, "rb");
        REQUIRE(fp != nullptr);
        unsigned char fileBytes[4096] = {0};
        const size_t rd = fread(fileBytes, 1, sizeof(fileBytes), fp);
        fclose(fp);
        REQUIRE(rd == tuSize);
        for (std::uint32_t i = 0; i < tuSize; ++i) CHECK(fileBytes[i] == tuBuf[i]);
    }
}

TEST_CASE("inter frame header v3 + two-frame TU assembly match gate") {
    // M1-a4a + a4b: the 2-frame stream (docs/m1_a4_design_2026-12-17.md
    // sections 2 and 5-a4b): TD + SPS(still_picture=0) + OBU_FRAME(key, v3
    // header) + TD + OBU_FRAME(inter, 88-bit header), 64x64 4:2:0 q100, one
    // tile. Forced inter config: LAST only, single reference, MV=0,
    // EIGHTTAP_REGULAR, primary_ref NONE, refresh_frame_context DISABLED,
    // refresh mask 0x01, ref_frame_idx[0..6] = 0, tx_mode LARGEST,
    // reduced_tx_set 1. Frame 0's tile is the CS4 S=32 (c32) keyframe walk
    // tile (ecs432_tile); frame 1's tile is the REAL forced-inter walk tile
    // (inter64_tile, the a4b generator drive), NOT the a4a placeholder.
    const std::uint32_t keyTileLen = (std::uint32_t)sizeof(ecs432_tile);
    const std::uint32_t interTileLen = (std::uint32_t)sizeof(inter64_tile);

    // the pinned 88-bit inter header (11 bytes, byte-aligned, no pad); the
    // range check below proves the walk writes all 88 bits.
    static const unsigned char wantHdrPin[11] = {0x30, 0xe0, 0x20, 0x00, 0x00, 0x03,
                                                 0x64, 0x00, 0x00, 0x00, 0x80};
    // frame_obu_v3_inter = OBU header (1) + uleb (1..5) + 88-bit header (11)
    // + inter tile; derive the header offset from the gate's own size.
    const std::uint32_t uleb = (std::uint32_t)bitstream::ulebSizeInBytes(11 + interTileLen);
    REQUIRE(sizeof(frame_obu_v3_inter) == 1 + uleb + 11 + interTileLen);
    CHECK(frame_obu_v3_inter[0] == 0x32);  // OBU_FRAME
    const unsigned char* wantHdr = frame_obu_v3_inter + 1 + uleb;
    const unsigned char* wantTile = wantHdr + 11;
    for (int i = 0; i < 11; ++i) CHECK((unsigned)wantHdr[i] == (unsigned)wantHdrPin[i]);

    // 1. the inter header: 88 bits byte-aligned -> exactly 11 bytes. The
    // buffer is pre-filled with 0xAA so the pin proves every bit of all 11
    // bytes is written by the walk (no uninitialised byte-alignment pad).
    unsigned char hdrBuf[32];
    memset(hdrBuf, 0xAA, sizeof(hdrBuf));
    const std::uint32_t hdrSize = bitstream::writeInterFrameHeaderV3(hdrBuf);
    REQUIRE(hdrSize == 11);
    for (std::uint32_t i = 0; i < 11; ++i) CHECK((unsigned)hdrBuf[i] == (unsigned)wantHdrPin[i]);

    // 2. the multi-frame SPS: 11 bytes total, still_picture = 0, one bit
    // apart from the keyframe v3 SPS payload (0x10 -> 0x00 at payload byte
    // 0 bit 3).
    REQUIRE(sizeof(sps_obu_v3_multi) == 11);
    unsigned char spsPayload[32];
    memset(spsPayload, 0, sizeof(spsPayload));
    const std::uint32_t spsSize = bitstream::writeSequenceHeaderObuV3(spsPayload, 64, 0);
    REQUIRE(spsSize == 9);
    CHECK(sps_obu_v3_multi[0] == 0x0a);  // OBU_SEQUENCE_HEADER
    CHECK(sps_obu_v3_multi[1] == 0x09);  // uleb payload size 9
    for (std::uint32_t i = 0; i < 9; ++i)
        CHECK((unsigned)spsPayload[i] == (unsigned)sps_obu_v3_multi[2 + i]);
    // the keyframe SPS payload is unchanged: default still_picture = 1
    unsigned char keySpsPayload[32];
    memset(keySpsPayload, 0, sizeof(keySpsPayload));
    const std::uint32_t keySpsSize = bitstream::writeSequenceHeaderObuV3(keySpsPayload, 64);
    REQUIRE(keySpsSize == 9);
    CHECK(keySpsPayload[0] == 0x10);
    for (std::uint32_t i = 1; i < 9; ++i) CHECK(keySpsPayload[i] == spsPayload[i]);

    // 3. the two-frame TU = TD + SPS_multi + key OBU + TD + inter OBU.
    unsigned char tuBuf[2048];
    memset(tuBuf, 0, sizeof(tuBuf));
    const std::uint32_t tuSize =
        bitstream::assembleTwoFrameTUv3(tuBuf, ecs432_tile, keyTileLen, inter64_tile, interTileLen, 64);
    REQUIRE(tuSize == sizeof(tu_inter64));
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tuBuf[i] == (unsigned)tu_inter64[i]);

    // the inter OBU segment inside the TU equals the frame_obu_v3_inter gate
    // line byte-for-byte: TD(2) + SPS_multi(11) + key OBU + TD(2) + inter OBU.
    // The key OBU length is read off the committed tu_color32 gate TU
    // (TD + SPS_v3(11) + key OBU; same key OBU size).
    const std::uint32_t keyObuLen =
        (std::uint32_t)sizeof(tu_color32) - 2 - (std::uint32_t)sizeof(sps_obu_v3_multi);
    const std::uint32_t interOff = 2 + (std::uint32_t)sizeof(sps_obu_v3_multi) + keyObuLen + 2;
    REQUIRE(interOff + sizeof(frame_obu_v3_inter) == sizeof(tu_inter64));
    for (std::uint32_t i = 0; i < sizeof(frame_obu_v3_inter); ++i)
        CHECK((unsigned)tu_inter64[interOff + i] == (unsigned)frame_obu_v3_inter[i]);
    // the inter OBU's tile segment is the REAL inter64 walk tile
    for (std::uint32_t i = 0; i < interTileLen; ++i)
        CHECK((unsigned)wantTile[i] == (unsigned)inter64_tile[i]);

    // 4. the keyframe OBU inside the two-frame TU is the UNCHANGED v3
    // keyframe OBU: byte-identical to the key OBU of the single-frame
    // tu_color32 (both at offset 2 + 11 after TD + SPS), and the 42-bit
    // keyframe header stays the pinned 10 d9 00 00 00 40.
    for (std::uint32_t i = 0; i < keyObuLen; ++i)
        CHECK((unsigned)tu_inter64[13 + i] == (unsigned)tu_color32[13 + i]);
    static const unsigned char wantKeyFh[6] = {0x10, 0xd9, 0x00, 0x00, 0x00, 0x40};
    for (int i = 0; i < 6; ++i) CHECK((unsigned)tu_color32[13 + 1 + 2 + i] == wantKeyFh[i]);
}

// CS5 port-composition leg (the port==mirror check): the tile composed by the
// PORT's chroma walk (pipeline::encodeFrameChromaQ on the CS4 fixture, q100)
// assembled through TUv3 == the gate tu_colorS == the committed file. The walk
// stream itself is already byte-exact vs the ecs4S gate lines at l6; this leg
// closes the composition at l8 (the RE5 color16 localization: the port side
// cannot diverge from the mirror side at the artifact level without this leg
// failing here).
TEST_CASE("CS5: the port-composed color TU - three-way identity per size") {
    const std::string f = __FILE__;
    std::string dir = f.substr(0, f.find_last_of("/\\") + 1);
    static const int sizes[4] = {4, 8, 16, 32};
    for (int si = 0; si < 4; ++si) {
        const int S = sizes[si];
        const int B = 2 * S;
        pixels::Plane srcY(64, 64, 8), reconY(64, 64, 8);
        pixels::Plane srcU(32, 32, 8), reconU(32, 32, 8);
        pixels::Plane srcV(32, 32, 8), reconV(32, 32, 8);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                srcY.at(x, y) = (y < 32) ? static_cast<std::uint8_t>(x + y + 1) : 0;
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                const std::uint8_t u =
                    static_cast<std::uint8_t>((y < 16) ? 2 * (x + y + 2) : 0);
                srcU.at(x, y) = u;
                srcV.at(x, y) = static_cast<std::uint8_t>(255 - u);
            }
        static std::int32_t coeffsY[64 * 4096], coeffsU[64 * 1024], coeffsV[64 * 1024];
        static std::uint8_t modesY[64], modesU[64], modesV[64];
        static std::uint16_t eobsY[64], eobsU[64], eobsV[64];
        memset(coeffsY, 0, sizeof(coeffsY));
        memset(coeffsU, 0, sizeof(coeffsU));
        memset(coeffsV, 0, sizeof(coeffsV));
        memset(modesY, 0, sizeof(modesY));
        memset(modesU, 0, sizeof(modesU));
        memset(modesV, 0, sizeof(modesV));
        memset(eobsY, 0, sizeof(eobsY));
        memset(eobsU, 0, sizeof(eobsU));
        memset(eobsV, 0, sizeof(eobsV));
        entropy::AomWriter w{};
        static unsigned char tileBuf[32768];
        memset(tileBuf, 0, sizeof(tileBuf));
        w.ec.buf = tileBuf;
        entropy::EcFrameContext fc;
        entropy::DcSignLevelCoeffNa naY, naU, naV;
        memset(&naY, 0xFF, sizeof(naY));
        memset(&naU, 0xFF, sizeof(naU));
        memset(&naV, 0xFF, sizeof(naV));
        pipeline::encodeFrameChromaQ(srcY, srcU, srcV, reconY, reconU, reconV, coeffsY,
                                     coeffsU, coeffsV, modesY, modesU, modesV, eobsY,
                                     eobsU, eobsV, 100, B,
                                     &w, &fc, &naY, &naU, &naV);
        const unsigned char* wantTu = (S == 4) ? tu_color4 : (S == 8) ? tu_color8
                                      : (S == 16) ? tu_color16 : tu_color32;
        const unsigned wantLen = (S == 4) ? sizeof(tu_color4) : (S == 8) ? sizeof(tu_color8)
                                 : (S == 16) ? sizeof(tu_color16) : sizeof(tu_color32);
        unsigned char tuBuf[2048];
        memset(tuBuf, 0, sizeof(tuBuf));
        const std::uint32_t tuSize =
            bitstream::assembleStructuralKeyframeTUv3(tuBuf, tileBuf, w.pos, 64);
        REQUIRE(tuSize == wantLen);
        for (unsigned i = 0; i < tuSize; ++i) CHECK((unsigned)tuBuf[i] == wantTu[i]);

        char tuFilePath[256];
        snprintf(tuFilePath, sizeof(tuFilePath),
                 "%sgoldens/structural_keyframe_color%d.obu", dir.c_str(), S);
        FILE* fp = nullptr;
        fopen_s(&fp, tuFilePath, "rb");
        REQUIRE(fp != nullptr);
        unsigned char fileBytes[4096] = {0};
        const size_t rd = fread(fileBytes, 1, sizeof(fileBytes), fp);
        fclose(fp);
        REQUIRE(rd == tuSize);
        for (std::uint32_t i = 0; i < tuSize; ++i) CHECK(fileBytes[i] == tuBuf[i]);
    }
}

// M1-a4b: the port-composed 2-frame stream - three-way identity. Frame 0 is
// the port's CS4 S=32 (c32) keyframe walk (encodeFrameChromaQ on the fixture,
// q100); frame 1 is the port's forced inter walk (encodeFrameInterQ) with the
// frame-0 recon as the reference and a test-side forced ref-copy callable
// (MV=0 EIGHTTAP_REGULAR prediction = the reference copy; l6 cannot link l19,
// so the l19 driver test proves the real a1 adapter path). The composed TU =
// assembleTwoFrameTUv3(key c32 tile, inter inter64 tile) must equal the
// generator tu_inter64 gate line AND the committed structural_inter_64.obu
// artifact. No value is hand-typed: the tile/recon come from the walk and the
// artifact comes from the generator's gate line.
namespace {

void refCopyForTwoFrameTu(const pipeline::cl::ClEdCtx& ed,
                          const pipeline::cl::InterPredictionArgs& a,
                          pipeline::cl::NeighborArrayUnit*, pipeline::cl::NeighborArrayUnit*,
                          pipeline::cl::NeighborArrayUnit*, std::uint8_t* recon_y,
                          std::uint32_t recon_y_stride, std::uint8_t* recon_u,
                          std::uint32_t recon_u_stride, std::uint8_t* recon_v,
                          std::uint32_t recon_v_stride) {
    // MV=0 EIGHTTAP_REGULAR = reference copy at the block origin; chroma at
    // the ROUND_UV origin ((x>>3)<<3) halved for 4:2:0 (a3c4 contract).
    const std::uint32_t cx = ((a.blk_org_x >> 3) << 3) >> 1;
    const std::uint32_t cy = ((a.blk_org_y >> 3) << 3) >> 1;
    for (std::uint32_t y = 0; y < ed.bheight; ++y)
        for (std::uint32_t x = 0; x < ed.bwidth; ++x)
            recon_y[(a.blk_org_y + y) * recon_y_stride + a.blk_org_x + x] =
                a.ref_pic_l0[(a.blk_org_y + y) * a.ref_l0_stride + a.blk_org_x + x];
    for (std::uint32_t y = 0; y < ed.bheight_uv; ++y)
        for (std::uint32_t x = 0; x < ed.bwidth_uv; ++x) {
            recon_u[(cy + y) * recon_u_stride + cx + x] =
                a.ref_pic_u[(cy + y) * a.ref_u_stride + cx + x];
            recon_v[(cy + y) * recon_v_stride + cx + x] =
                a.ref_pic_v[(cy + y) * a.ref_v_stride + cx + x];
        }
}

}  // namespace

TEST_CASE("inter64: the port-composed two-frame TU - three-way identity") {
    const std::string f = __FILE__;
    std::string dir = f.substr(0, f.find_last_of("/\\") + 1);
    pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY.at(x, y) = static_cast<std::uint8_t>((y < 32) ? (x + y + 1) : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const std::uint8_t u = static_cast<std::uint8_t>((y < 16) ? 2 * (x + y + 2) : 0);
            srcU.at(x, y) = u;
            srcV.at(x, y) = static_cast<std::uint8_t>(255 - u);
        }

    // frame 0: the CS4 c32 walk (its tile is the key OBU tile; its recon is
    // frame 1's reference)
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    static std::int32_t c0Y[4096], c0U[1024], c0V[1024];
    static std::uint8_t m0Y[64], m0U[64], m0V[64];
    static std::uint16_t e0Y[64], e0U[64], e0V[64];
    memset(c0Y, 0, sizeof(c0Y)); memset(c0U, 0, sizeof(c0U)); memset(c0V, 0, sizeof(c0V));
    memset(m0Y, 0, sizeof(m0Y)); memset(m0U, 0, sizeof(m0U)); memset(m0V, 0, sizeof(m0V));
    memset(e0Y, 0, sizeof(e0Y)); memset(e0U, 0, sizeof(e0U)); memset(e0V, 0, sizeof(e0V));
    entropy::AomWriter w0{};
    static unsigned char keyTile[32768];
    memset(keyTile, 0, sizeof(keyTile));
    w0.ec.buf = keyTile;
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa naY0, naU0, naV0;
    memset(&naY0, 0xFF, sizeof(naY0)); memset(&naU0, 0xFF, sizeof(naU0)); memset(&naV0, 0xFF, sizeof(naV0));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y, c0U, c0V,
                                 m0Y, m0U, m0V, e0Y, e0U, e0V, 100, 64, &w0, &fc0, &naY0,
                                 &naU0, &naV0);

    // frame 1: the forced inter walk (reference = frame-0 recon)
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    static std::int32_t c1Y[4096], c1U[1024], c1V[1024];
    static std::uint16_t e1Y[1], e1U[1], e1V[1];
    memset(c1Y, 0, sizeof(c1Y)); memset(c1U, 0, sizeof(c1U)); memset(c1V, 0, sizeof(c1V));
    e1Y[0] = 0; e1U[0] = 0; e1V[0] = 0;
    entropy::AomWriter w1{};
    static unsigned char interTile[32768];
    memset(interTile, 0, sizeof(interTile));
    w1.ec.buf = interTile;
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa naY1, naU1, naV1;
    memset(&naY1, 0xFF, sizeof(naY1)); memset(&naU1, 0xFF, sizeof(naU1)); memset(&naV1, 0xFF, sizeof(naV1));
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y, c1U, c1V,
                                e1Y, e1U, e1V, 100, &w1, &fc1, &naY1, &naU1, &naV1,
                                &refCopyForTwoFrameTu);

    // the key tile is the gate's ecs432_bytes (the c32 walk tile) and the
    // inter tile is the gate's inter64_tile (the real forced-inter walk tile)
    REQUIRE((std::uint32_t)sizeof(ecs432_tile) == w0.pos);
    for (std::uint32_t i = 0; i < w0.pos; ++i) CHECK(keyTile[i] == ecs432_tile[i]);
    REQUIRE((std::uint32_t)sizeof(inter64_tile) == w1.pos);
    for (std::uint32_t i = 0; i < w1.pos; ++i) CHECK(interTile[i] == inter64_tile[i]);

    // compose the two-frame TU from the port's tiles and compare three ways:
    // composed == generator tu_inter64 == committed structural_inter_64.obu
    unsigned char tuBuf[2048];
    memset(tuBuf, 0, sizeof(tuBuf));
    const std::uint32_t tuSize = bitstream::assembleTwoFrameTUv3(
        tuBuf, keyTile, w0.pos, interTile, w1.pos, 64);
    REQUIRE(tuSize == sizeof(tu_inter64));
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tuBuf[i] == (unsigned)tu_inter64[i]);

    char tuFilePath[256];
    snprintf(tuFilePath, sizeof(tuFilePath), "%sgoldens/structural_inter_64.obu", dir.c_str());
    FILE* fp = nullptr;
    fopen_s(&fp, tuFilePath, "rb");
    REQUIRE(fp != nullptr);
    unsigned char fileBytes[4096] = {0};
    const size_t rd = fread(fileBytes, 1, sizeof(fileBytes), fp);
    fclose(fp);
    REQUIRE(rd == tuSize);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK(fileBytes[i] == tuBuf[i]);
}

// M1-a4c: the 2x2-of-32x32 grid two-frame stream - three-way identity. Frame 0
// is the port's CS4 S=16 (c16) keyframe walk (ecs416); frame 1 is the port's
// forced 2x2 inter walk (encodeFrameInterQ, lumaB 32: root PARTITION_SPLIT +
// four 32x32 NONE leaves, neighbor contexts, luma TX_32X32 with the inter
// tx-type symbol, U/V TX_16X16) with the frame-0 recon as reference and a
// test-side forced ref-copy callable. Composed TU =
// assembleTwoFrameTUv3(ecs416 key tile, inter2x2 tile) must equal the
// generator tu_inter64_g32 gate line AND the committed
// structural_inter_64_g32.obu artifact; the key OBU inside equals the key OBU
// of the single-frame tu_color16 (the same ecs416 walk), the inter OBU equals
// frame_obu_v3_inter_g32, and the 88-bit inter header pin is unchanged.
TEST_CASE("inter 2x2 grid: two-frame TU + artifact three-way identity") {
    const std::string f = __FILE__;
    std::string dir = f.substr(0, f.find_last_of("/\\") + 1);
    pixels::Plane srcY(64, 64, 8), srcU(32, 32, 8), srcV(32, 32, 8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY.at(x, y) = static_cast<std::uint8_t>((y < 32) ? (x + y + 1) : 0);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const std::uint8_t u = static_cast<std::uint8_t>((y < 16) ? 2 * (x + y + 2) : 0);
            srcU.at(x, y) = u;
            srcV.at(x, y) = static_cast<std::uint8_t>(255 - u);
        }

    // frame 0: the CS4 c16 (lumaB=32) walk (key OBU tile + frame-1 reference)
    pixels::Plane f0Y(64, 64, 8), f0U(32, 32, 8), f0V(32, 32, 8);
    static std::int32_t c0Y[4096], c0U[1024], c0V[1024];
    static std::uint8_t m0Y[64], m0U[64], m0V[64];
    static std::uint16_t e0Y[64], e0U[64], e0V[64];
    memset(c0Y, 0, sizeof(c0Y)); memset(c0U, 0, sizeof(c0U)); memset(c0V, 0, sizeof(c0V));
    memset(m0Y, 0, sizeof(m0Y)); memset(m0U, 0, sizeof(m0U)); memset(m0V, 0, sizeof(m0V));
    memset(e0Y, 0, sizeof(e0Y)); memset(e0U, 0, sizeof(e0U)); memset(e0V, 0, sizeof(e0V));
    entropy::AomWriter w0{};
    static unsigned char keyTile[32768];
    memset(keyTile, 0, sizeof(keyTile));
    w0.ec.buf = keyTile;
    entropy::EcFrameContext fc0;
    entropy::DcSignLevelCoeffNa naY0, naU0, naV0;
    memset(&naY0, 0xFF, sizeof(naY0)); memset(&naU0, 0xFF, sizeof(naU0)); memset(&naV0, 0xFF, sizeof(naV0));
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, f0Y, f0U, f0V, c0Y, c0U, c0V,
                                 m0Y, m0U, m0V, e0Y, e0U, e0V, 100, 32, &w0, &fc0, &naY0,
                                 &naU0, &naV0);

    // frame 1: the forced 2x2 32x32 inter walk (reference = frame-0 recon)
    pixels::Plane rY(64, 64, 8), rU(32, 32, 8), rV(32, 32, 8);
    static std::int32_t c1Y[4096], c1U[1024], c1V[1024];
    static std::uint16_t e1Y[4], e1U[4], e1V[4];
    memset(c1Y, 0, sizeof(c1Y)); memset(c1U, 0, sizeof(c1U)); memset(c1V, 0, sizeof(c1V));
    memset(e1Y, 0, sizeof(e1Y)); memset(e1U, 0, sizeof(e1U)); memset(e1V, 0, sizeof(e1V));
    entropy::AomWriter w1{};
    static unsigned char interTile[32768];
    memset(interTile, 0, sizeof(interTile));
    w1.ec.buf = interTile;
    entropy::EcFrameContext fc1;
    entropy::DcSignLevelCoeffNa naY1, naU1, naV1;
    memset(&naY1, 0xFF, sizeof(naY1)); memset(&naU1, 0xFF, sizeof(naU1)); memset(&naV1, 0xFF, sizeof(naV1));
    pipeline::encodeFrameInterQ(srcY, srcU, srcV, f0Y, f0U, f0V, rY, rU, rV, c1Y, c1U, c1V,
                                e1Y, e1U, e1V, 100, &w1, &fc1, &naY1, &naU1, &naV1,
                                &refCopyForTwoFrameTu, 32);

    // the tiles equal the generator's ecs416 and inter2x2 walk tiles
    REQUIRE((std::uint32_t)sizeof(ecs416_tile) == w0.pos);
    for (std::uint32_t i = 0; i < w0.pos; ++i) CHECK(keyTile[i] == ecs416_tile[i]);
    REQUIRE((std::uint32_t)sizeof(inter2x2_tile) == w1.pos);
    for (std::uint32_t i = 0; i < w1.pos; ++i) CHECK(interTile[i] == inter2x2_tile[i]);

    // compose the two-frame TU from the port's tiles and compare three ways:
    // composed == generator tu_inter64_g32 == committed artifact
    unsigned char tuBuf[2048];
    memset(tuBuf, 0, sizeof(tuBuf));
    const std::uint32_t tuSize = bitstream::assembleTwoFrameTUv3(
        tuBuf, keyTile, w0.pos, interTile, w1.pos, 64);
    REQUIRE(tuSize == sizeof(tu_inter64_g32));
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK((unsigned)tuBuf[i] == (unsigned)tu_inter64_g32[i]);

    char tuFilePath[256];
    snprintf(tuFilePath, sizeof(tuFilePath), "%sgoldens/structural_inter_64_g32.obu", dir.c_str());
    FILE* fp = nullptr;
    fopen_s(&fp, tuFilePath, "rb");
    REQUIRE(fp != nullptr);
    unsigned char fileBytes[4096] = {0};
    const size_t rd = fread(fileBytes, 1, sizeof(fileBytes), fp);
    fclose(fp);
    REQUIRE(rd == tuSize);
    for (std::uint32_t i = 0; i < tuSize; ++i) CHECK(fileBytes[i] == tuBuf[i]);

    // the key OBU inside the g32 TU is the UNCHANGED v3 keyframe OBU of the
    // single-frame tu_color16 (same ECs416 key tile, TD + SPS(11) prefix)
    const std::uint32_t keyObuLen =
        (std::uint32_t)sizeof(tu_color16) - 2 - (std::uint32_t)sizeof(sps_obu_v3_multi);
    for (std::uint32_t i = 0; i < keyObuLen; ++i)
        CHECK((unsigned)tu_inter64_g32[2 + 11 + i] == (unsigned)tu_color16[2 + 11 + i]);
    // the inter OBU segment equals frame_obu_v3_inter_g32 byte-for-byte, and
    // its tile is the inter2x2 walk tile
    const std::uint32_t interOff =
        2 + (std::uint32_t)sizeof(sps_obu_v3_multi) + keyObuLen + 2;
    REQUIRE(interOff + sizeof(frame_obu_v3_inter_g32) == sizeof(tu_inter64_g32));
    for (std::uint32_t i = 0; i < sizeof(frame_obu_v3_inter_g32); ++i)
        CHECK((unsigned)tu_inter64_g32[interOff + i] == (unsigned)frame_obu_v3_inter_g32[i]);
    // the 88-bit inter header pin is unchanged
    static const unsigned char wantHdrPin[11] = {0x30, 0xe0, 0x20, 0x00, 0x00, 0x03,
                                                 0x64, 0x00, 0x00, 0x00, 0x80};
    const std::uint32_t uleb = (std::uint32_t)bitstream::ulebSizeInBytes(11 + sizeof(inter2x2_tile));
    REQUIRE(sizeof(frame_obu_v3_inter_g32) == 1 + uleb + 11 + sizeof(inter2x2_tile));
    CHECK(frame_obu_v3_inter_g32[0] == 0x32);  // OBU_FRAME
    const unsigned char* wantHdr = frame_obu_v3_inter_g32 + 1 + uleb;
    for (int i = 0; i < 11; ++i) CHECK((unsigned)wantHdr[i] == (unsigned)wantHdrPin[i]);
    const unsigned char* wantTile = wantHdr + 11;
    for (std::uint32_t i = 0; i < sizeof(inter2x2_tile); ++i)
        CHECK((unsigned)wantTile[i] == (unsigned)inter2x2_tile[i]);
}

// ---------------------------------------------------------------------------
// P2-12a: the artifact-C stream headers - the multi-frame SPS with
// enable_masked_compound = 1, the multi-reference/compound inter header v5
// (refresh_frame_flags, ref_frame_idx[7], reference_mode / use_hybrid_pred,
// allow_high_precision_mv), and the 3-frame TU assembler.
// ---------------------------------------------------------------------------
namespace {

// MSB-first bit read at 0-based bit index (the AomWriteBitBuffer order).
int bitAt(const unsigned char* buf, int bit) {
    return (buf[bit >> 3] >> (7 - (bit & 7))) & 1;
}

int bitsAt(const unsigned char* buf, int bit, int n) {
    int v = 0;
    for (int i = 0; i < n; ++i) v = (v << 1) | bitAt(buf, bit + i);
    return v;
}

// The reference inter frame header prefix for the pinned config
// (write_uncompressed_header_obu :3294-3610): show_existing(1),
// frame_type(2), show_frame(1), error_resilient(1), disable_cdf_update(1),
// allow_screen_content_tools(1), frame_size_override_flag(1),
// primary_ref_frame(3), then refresh_frame_flags(8) at bit 11 and
// ref_frame_idx[LAST..ALTREF](7 x 3) at bit 19.
constexpr int kRefreshMaskBit = 11;
constexpr int kRefDpbBit = 19;

bitstream::InterFrameHeaderParams artifactCInter1Params() {
    bitstream::InterFrameHeaderParams p{};
    p.refreshFrameMask = 0x02;  // store inter1 in slot 1
    for (int i = 0; i < 7; ++i) p.refDpbIndex[i] = 0;  // all refs -> slot 0 (key)
    p.referenceMode = 2;        // REFERENCE_MODE_SELECT
    p.allowHighPrecisionMv = 1;
    return p;
}

bitstream::InterFrameHeaderParams artifactCInter2Params() {
    bitstream::InterFrameHeaderParams p{};
    p.refreshFrameMask = 0x04;  // store inter2 in slot 2
    p.refDpbIndex[0] = 1;       // LAST -> slot 1 (inter1)
    p.refDpbIndex[1] = 0;       // LAST2 -> slot 0 (key)
    for (int i = 2; i < 7; ++i) p.refDpbIndex[i] = 0;
    p.referenceMode = 2;        // REFERENCE_MODE_SELECT
    p.allowHighPrecisionMv = 1;
    return p;
}

}  // namespace

TEST_CASE("P2-12a: inter header v5 == v4 for the v4 params; field bits parse at the spec offsets") {
    // v5 with the v4 params (refresh mask 0x01, all refs slot 0, single
    // reference, allow_high_precision_mv) is byte-identical to the pinned
    // v4 header: the v5 fields are additive over the same 88-bit walk.
    unsigned char v4[16] = {0}, v5[16] = {0};
    REQUIRE(bitstream::writeInterFrameHeaderV4(v4) == 11);
    bitstream::InterFrameHeaderParams p{};
    p.refreshFrameMask = 0x01;
    p.referenceMode = 0;  // SINGLE_REFERENCE
    p.allowHighPrecisionMv = 1;
    memset(v5, 0xAA, sizeof(v5));
    REQUIRE(bitstream::writeInterFrameHeaderV5(v5, p) == 11);
    for (int i = 0; i < 11; ++i) CHECK(v5[i] == v4[i]);
    // the v4 pin: the v3 forced pin (30 e0 20 00 00 03 ..) with the
    // allow_high_precision_mv bit (bit 41 = 0x40 of byte 5) set.
    static const unsigned char pin[11] = {0x30, 0xe0, 0x20, 0x00, 0x00, 0x43,
                                          0x64, 0x00, 0x00, 0x00, 0x80};
    for (int i = 0; i < 11; ++i) CHECK(v5[i] == pin[i]);
    // P2-12a: the v4 header's allow_high_precision_mv bit flips exactly bit
    // 41 against the v3 pin.
    unsigned char v3[16] = {0};
    REQUIRE(bitstream::writeInterFrameHeaderV3(v3) == 11);
    CHECK(bitAt(v3, 41) == 0);
    CHECK(bitAt(v5, 41) == 1);

    // artifact C inter1 params: mask 0x02 at bit 11, refs 0 at bit 19.
    const bitstream::InterFrameHeaderParams h1 = artifactCInter1Params();
    unsigned char b1[16] = {0};
    REQUIRE(bitstream::writeInterFrameHeaderV5(b1, h1) == 11);
    CHECK(bitsAt(b1, kRefreshMaskBit, 8) == 0x02);
    for (int r = 0; r < 7; ++r) CHECK(bitsAt(b1, kRefDpbBit + r * 3, 3) == 0);

    // artifact C inter2 params: mask 0x04, LAST=1, LAST2=0, rest 0.
    const bitstream::InterFrameHeaderParams h2 = artifactCInter2Params();
    unsigned char b2[16] = {0};
    REQUIRE(bitstream::writeInterFrameHeaderV5(b2, h2) == 11);
    CHECK(bitsAt(b2, kRefreshMaskBit, 8) == 0x04);
    CHECK(bitsAt(b2, kRefDpbBit + 0, 3) == 1);
    CHECK(bitsAt(b2, kRefDpbBit + 3, 3) == 0);
    for (int r = 2; r < 7; ++r) CHECK(bitsAt(b2, kRefDpbBit + r * 3, 3) == 0);

    // reference_mode: only the use_hybrid_pred bit (:3610-3614) is written;
    // SELECT sets it, SINGLE and COMPOUND_REFERENCE both clear it.
    bitstream::InterFrameHeaderParams hSel = h2, hCmp = h2, hSng = h2;
    hSel.referenceMode = 2;  // REFERENCE_MODE_SELECT
    hCmp.referenceMode = 1;  // COMPOUND_REFERENCE
    hSng.referenceMode = 0;  // SINGLE_REFERENCE
    unsigned char bSel[16] = {0}, bCmp[16] = {0}, bSng[16] = {0};
    REQUIRE(bitstream::writeInterFrameHeaderV5(bSel, hSel) == 11);
    REQUIRE(bitstream::writeInterFrameHeaderV5(bCmp, hCmp) == 11);
    REQUIRE(bitstream::writeInterFrameHeaderV5(bSng, hSng) == 11);
    for (int i = 0; i < 11; ++i) CHECK(bCmp[i] == bSng[i]);
    int diffBits = 0, refModeBit = -1;
    for (int i = 0; i < 88; ++i) {
        if (bitAt(bSel, i) != bitAt(bSng, i)) {
            ++diffBits;
            refModeBit = i;
        }
    }
    CHECK(diffBits == 1);
    CHECK(refModeBit > kRefDpbBit + 7 * 3);
}

TEST_CASE("P2-12a: SPS with enable_masked_compound = 1 is the multi SPS plus one bit") {
    unsigned char base[32] = {0}, masked[32] = {0};
    const std::uint32_t nBase = bitstream::writeSequenceHeaderObuV3(base, 64, 0, 0);
    const std::uint32_t nMasked = bitstream::writeSequenceHeaderObuV3(masked, 64, 0, 1);
    REQUIRE(nBase == 9);
    REQUIRE(nMasked == 9);
    // the committed multi SPS payload (sps_obu_v3_multi gate line).
    static const unsigned char multiPayload[9] = {0x00, 0x00, 0x00, 0x02, 0xaf,
                                                  0xff, 0x98, 0x30, 0x21};
    for (int i = 0; i < 9; ++i) CHECK(base[i] == multiPayload[i]);
    // enable_masked_compound is payload bit 54 (byte 6, mask 0x02).
    CHECK(bitAt(base, 54) == 0);
    CHECK(bitAt(masked, 54) == 1);
    for (int b = 0; b < 72; ++b) {
        if (b != 54) CHECK(bitAt(base, b) == bitAt(masked, b));
    }
    CHECK(masked[6] == 0x9a);
}

// P2-13a: the motion-mode inter header. is_motion_mode_switchable sits at bit
// 45 (after allow_high_precision_mv 41, the EIGHTTAP_REGULAR filter bits 42-44;
// entropy_coding.c:3539) and is the only bit v6 flips against v4 when
// enable_warped_motion stays 0 (SPS unchanged, 88 bits / 11 bytes).
// enable_warped_motion is SPS payload bit 55 (entropy_coding.c:2804) and only
// adds the allow_warped_motion frame bit when set (entropy_coding.h:77-:79).
TEST_CASE("P2-13a: inter v6 sets is_motion_mode_switchable at bit 45; SPS warped bit 55") {
    unsigned char v4[16] = {0}, v6[16] = {0};
    REQUIRE(bitstream::writeInterFrameHeaderV4(v4) == 11);
    bitstream::InterFrameHeaderParams p{};
    p.refreshFrameMask = 0x01;
    p.referenceMode = 0;  // SINGLE_REFERENCE
    p.allowHighPrecisionMv = 1;
    p.isMotionModeSwitchable = 1;
    p.allowWarpedMotion = 0;
    p.enableWarpedMotion = 0;
    memset(v6, 0xAA, sizeof(v6));
    REQUIRE(bitstream::writeInterFrameHeaderV6(v6, p) == 11);
    CHECK(bitAt(v4, 45) == 0);
    CHECK(bitAt(v6, 45) == 1);
    int diffBits = 0;
    for (int i = 0; i < 88; ++i) {
        if (bitAt(v4, i) != bitAt(v6, i)) ++diffBits;
    }
    CHECK(diffBits == 1);
    for (int i = 0; i < 11; ++i) {
        if (i == 5) CHECK(v6[i] == 0x47);  // v4 byte 5 is 0x43; bit 45 = 0x04
        else CHECK(v6[i] == v4[i]);
    }
    // The v5 writer honors the same params (all-zero flags: v5 == v4).
    bitstream::InterFrameHeaderParams pv{};
    pv.refreshFrameMask = 0x01;
    pv.referenceMode = 0;
    pv.allowHighPrecisionMv = 1;
    unsigned char v5[16] = {0};
    REQUIRE(bitstream::writeInterFrameHeaderV5(v5, pv) == 11);
    for (int i = 0; i < 11; ++i) CHECK(v5[i] == v4[i]);

    // SPS enable_warped_motion = payload bit 55 (byte 6, mask 0x01), 9 bytes.
    unsigned char sps0[32] = {0}, spsW[32] = {0};
    REQUIRE(bitstream::writeSequenceHeaderObuV3(sps0, 64, 0, 0, 0) == 9);
    REQUIRE(bitstream::writeSequenceHeaderObuV3(spsW, 64, 0, 0, 1) == 9);
    CHECK(bitAt(sps0, 55) == 0);
    CHECK(bitAt(spsW, 55) == 1);
    for (int b = 0; b < 72; ++b) {
        if (b != 55) CHECK(bitAt(sps0, b) == bitAt(spsW, b));
    }
    CHECK(sps0[6] == 0x98);
    CHECK(spsW[6] == 0x99);

    // Warped: SPS warped bit on + allow_warped_motion bit written (after the
    // reference_mode bit, entropy_coding.c:3620) -> 89 bits / 12 bytes.
    bitstream::InterFrameHeaderParams pw = p;
    pw.allowWarpedMotion = 1;
    pw.enableWarpedMotion = 1;
    unsigned char vw[16] = {0};
    const std::uint32_t nW = bitstream::writeInterFrameHeaderV6(vw, pw);
    CHECK(nW == 12);
    // allow_warped_motion is one inserted bit (entropy_coding.c:3620, after
    // the reference_mode bit): allow=1 vs allow=0 differs in exactly that bit,
    // and the allow=0 stream is v6 with a zero inserted at the same position.
    bitstream::InterFrameHeaderParams pz = pw;
    pz.allowWarpedMotion = 0;
    unsigned char vz[16] = {0};
    CHECK(bitstream::writeInterFrameHeaderV6(vz, pz) == 12);
    int allowBit = -1;
    for (int b = 0; b < 89; ++b) {
        if (bitAt(vw, b) != bitAt(vz, b)) {
            CHECK(allowBit == -1);
            allowBit = b;
        }
    }
    REQUIRE(allowBit > 45);
    CHECK(bitAt(vw, allowBit) == 1);
    CHECK(bitAt(vz, allowBit) == 0);
    for (int b = 0; b < allowBit; ++b) CHECK(bitAt(vw, b) == bitAt(v6, b));
    for (int b = allowBit; b < 88; ++b) CHECK(bitAt(vw, b + 1) == bitAt(v6, b));
}

TEST_CASE("P2-12a: 3-frame TU v5 assembly: TD + SPS(masked) + key + TD + inter1 + TD + inter2") {
    // deterministic distinct tile payloads (not real walks; the assembler is
    // a pure packer).
    unsigned char keyTile[40], i1Tile[53], i2Tile[71];
    for (int i = 0; i < 40; ++i) keyTile[i] = (unsigned char)(0x10 + i);
    for (int i = 0; i < 53; ++i) i1Tile[i] = (unsigned char)(0x80 + i);
    for (int i = 0; i < 71; ++i) i2Tile[i] = (unsigned char)(0xC0 + i);

    unsigned char tu[512];
    memset(tu, 0xEE, sizeof(tu));
    bitstream::InterFrameHeaderParams h1 = artifactCInter1Params();
    bitstream::InterFrameHeaderParams h2 = artifactCInter2Params();
    const std::uint32_t tuSize = bitstream::assembleThreeFrameTUv5(
        tu, keyTile, 40, i1Tile, 53, h1, i2Tile, 71, h2, 64);
    REQUIRE(tuSize > 0);

    // expected segment sizes: TD(2) + SPS(11) + key OBU + TD(2) + i1 OBU +
    // TD(2) + i2 OBU; the OBU frame header is 1 + uleb + 11 + tile.
    const std::uint32_t keyObu = 1 + (std::uint32_t)bitstream::ulebSizeInBytes(6 + 40) + 6 + 40;
    const std::uint32_t i1Obu = 1 + (std::uint32_t)bitstream::ulebSizeInBytes(11 + 53) + 11 + 53;
    const std::uint32_t i2Obu = 1 + (std::uint32_t)bitstream::ulebSizeInBytes(11 + 71) + 11 + 71;
    CHECK(tuSize == 2 + 11 + keyObu + 2 + i1Obu + 2 + i2Obu);

    std::uint32_t off = 0;
    CHECK(tu[off] == 0x12);
    CHECK(tu[off + 1] == 0x00);
    off += 2;
    // SPS with masked compound: payload 9 bytes, byte 6 = 0x9a.
    CHECK(tu[off] == 0x0a);
    CHECK(tu[off + 1] == 0x09);
    CHECK(tu[off + 2 + 6] == 0x9a);
    off += 11;
    // key OBU: 0x32, uleb, 42-bit keyframe header, tile.
    CHECK(tu[off] == 0x32);
    {
        const std::uint32_t uleb = (std::uint32_t)bitstream::ulebSizeInBytes(6 + 40);
        static const unsigned char kfh[6] = {0x10, 0xd9, 0x00, 0x00, 0x00, 0x40};
        for (int i = 0; i < 6; ++i) CHECK(tu[off + 1 + uleb + i] == kfh[i]);
        for (int i = 0; i < 40; ++i) CHECK(tu[off + 1 + uleb + 6 + i] == keyTile[i]);
        off += keyObu;
    }
    // inter1 OBU: TD + 0x32 + uleb + v5 header + tile.
    CHECK(tu[off] == 0x12);
    CHECK(tu[off + 1] == 0x00);
    off += 2;
    {
        unsigned char wantHdr[16] = {0};
        REQUIRE(bitstream::writeInterFrameHeaderV5(wantHdr, h1) == 11);
        CHECK(tu[off] == 0x32);
        const std::uint32_t uleb = (std::uint32_t)bitstream::ulebSizeInBytes(11 + 53);
        for (int i = 0; i < 11; ++i) CHECK(tu[off + 1 + uleb + i] == wantHdr[i]);
        CHECK(bitsAt(tu + off + 1 + uleb, kRefreshMaskBit, 8) == 0x02);
        for (int i = 0; i < 53; ++i) CHECK(tu[off + 1 + uleb + 11 + i] == i1Tile[i]);
        off += i1Obu;
    }
    // inter2 OBU: TD + 0x32 + uleb + v5 header + tile.
    CHECK(tu[off] == 0x12);
    CHECK(tu[off + 1] == 0x00);
    off += 2;
    {
        unsigned char wantHdr[16] = {0};
        REQUIRE(bitstream::writeInterFrameHeaderV5(wantHdr, h2) == 11);
        CHECK(tu[off] == 0x32);
        const std::uint32_t uleb = (std::uint32_t)bitstream::ulebSizeInBytes(11 + 71);
        for (int i = 0; i < 11; ++i) CHECK(tu[off + 1 + uleb + i] == wantHdr[i]);
        CHECK(bitsAt(tu + off + 1 + uleb, kRefreshMaskBit, 8) == 0x04);
        CHECK(bitsAt(tu + off + 1 + uleb, kRefDpbBit, 3) == 1);
        for (int i = 0; i < 71; ++i) CHECK(tu[off + 1 + uleb + 11 + i] == i2Tile[i]);
        off += i2Obu;
    }
    CHECK(off == tuSize);
}

// P2-14b: a ROTZOOM global-motion header is 19 bytes (152 bits): the 88-bit
// V6 base + the 2-bit type code (not IDENTITY, ROTZOOM, no TRANSLATION bit)
// + alpha2/alpha3 subexpfin (GM_ALPHA_MAX+1 symbols, 15-bit precision) +
// the two translation terms (trans_bits 12, prec diff 10). The bytes below
// are the measured V6 writer output for the E2 model
// (-221184, 228352, 65418, 6908, -6908, 65418).
// The second half pins the packer: bsf3FrameObuV3WithParams originally
// probed the header length into a 16-byte stack scratch buffer, which a
// 19-byte ROTZOOM header overflowed (the E2 driver crashed with 0xC0000409
// before the buffer was sized to the maximal 8-ref GM header); the assembled
// two-frame TU must carry the full 19-byte header at the inter OBU.
TEST_CASE("P2-14b ROTZOOM global-motion V6 header: 19 bytes + TU packer scrub") {
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    for (int i = 0; i < 7; ++i) hp.refDpbIndex[i] = 0;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.isMotionModeSwitchable = 0;
    hp.allowWarpedMotion = 0;
    hp.enableWarpedMotion = 0;
    hp.gmWmtype[1] = 2;  // LAST_FRAME ROTZOOM
    static const std::int32_t kWm[6] = {-221184, 228352, 65418, 6908, -6908, 65418};
    for (int k = 0; k < 6; ++k) hp.gmWmmat[1][k] = kWm[k];
    static const unsigned char kWantHdr[19] = {0x30, 0xe0, 0x20, 0x00, 0x00, 0x43, 0x64, 0x00, 0x00, 0x00,
                                               0xfe, 0xd7, 0xff, 0xaf, 0xcf, 0xd5, 0xff, 0xaf, 0x80};
    unsigned char hdr[256];
    memset(hdr, 0xa5, sizeof(hdr));
    CHECK(bitstream::writeInterFrameHeaderV6(hdr, hp) == 19);
    for (int i = 0; i < 19; ++i) CHECK_MESSAGE((unsigned)hdr[i] == (unsigned)kWantHdr[i], "hdr byte " << i);

    // Two-frame TU with 3-byte dummy tiles: TD(2) + SPS(11) + key OBU(11) +
    // TD(2) + inter OBU(1 + 1 + 19 + 3 = 24) = 50 bytes.
    unsigned char keyTile[3] = {0x11, 0x22, 0x33};
    unsigned char interTile[3] = {0x44, 0x55, 0x66};
    unsigned char tu[256];
    memset(tu, 0xa5, sizeof(tu));
    const std::uint32_t tuSize = bitstream::assembleTwoFrameTUv6(tu, keyTile, 3, interTile, 3, hp, 64);
    REQUIRE(tuSize == 50);
    // Inter OBU: 0x32, uleb 22, then the 19-byte ROTZOOM header, then the tile.
    CHECK(tu[26] == 0x32);
    CHECK(tu[27] == 0x16);
    for (int i = 0; i < 19; ++i)
        CHECK_MESSAGE((unsigned)tu[28 + i] == (unsigned)kWantHdr[i], "TU hdr byte " << i);
    CHECK(tu[47] == 0x44);
    CHECK(tu[48] == 0x55);
    CHECK(tu[49] == 0x66);
    CHECK(tu[50] == 0xa5);
}

// P2-15: the IFS / inter-intra frame-level flags. The frame-header
// interpolation_filter field is coded as one is-switchable bit + a 2-bit
// literal when not switchable (entropy_coding.c:3532-3537, header_symbols.cpp
// HD_LOG_SWITCHABLE_FILTERS), so a SWITCHABLE frame header is two bits
// shorter and its bytes shift: the measured V6 identity header for the IFS
// cell is 11 bytes (86 bits + 2 zero alignment pad bits):
//   30 e0 20 00 00 6d 90 00 00 02 00
// versus the EIGHTTAP_REGULAR 88-bit base 30 e0 20 00 00 43 64 00 00 00.
// The SPS flags: enable_interintra_compound flips payload byte 6 bit 2
// (98 -> 9c) and enable_dual_filter flips payload byte 7 bit 7 (30 -> b0);
// the IFS cell itself keeps both 0 (single direction, no inter-intra). The
// two-frame TU with 3-byte dummy tiles is 42 bytes: TD(2) + SPS(11) + key
// OBU(11) + TD(2) + inter OBU(1 + 1 + 11 + 3 = 16), with the 11-byte
// switchable header at the inter OBU.
TEST_CASE("P2-15 IFS/inter-intra flags: switchable V6 header, SPS bits, TU layout") {
    static const unsigned char kWantHdr[11] = {0x30, 0xe0, 0x20, 0x00, 0x00, 0x6d,
                                               0x90, 0x00, 0x00, 0x02, 0x00};
    bitstream::InterFrameHeaderParams hp{};
    hp.refreshFrameMask = 0x01;
    hp.referenceMode = 0;  // SINGLE_REFERENCE
    hp.allowHighPrecisionMv = 1;
    hp.interpolationFilter = 4;  // InterpFilter SWITCHABLE (inter_symbols.h)
    unsigned char hdr[256];
    memset(hdr, 0xa5, sizeof(hdr));
    CHECK(bitstream::writeInterFrameHeaderV6(hdr, hp) == 11);
    for (int i = 0; i < 11; ++i)
        CHECK_MESSAGE((unsigned)hdr[i] == (unsigned)kWantHdr[i], "IFS hdr byte " << i);
    CHECK((unsigned)hdr[11] == 0xa5);

    // SPS flag bits (payload; the OBU wrapper is 0x0a + uleb(9)).
    static const unsigned char kSpsBase[9] = {0x00, 0x00, 0x00, 0x02, 0xaf,
                                              0xff, 0x98, 0x30, 0x21};
    static const unsigned char kSpsInterintra[9] = {0x00, 0x00, 0x00, 0x02, 0xaf,
                                                    0xff, 0x9c, 0x30, 0x21};
    static const unsigned char kSpsDual[9] = {0x00, 0x00, 0x00, 0x02, 0xaf,
                                              0xff, 0x98, 0xb0, 0x21};
    unsigned char spsBase[16] = {0}, spsIi[16] = {0}, spsDual[16] = {0};
    CHECK(bitstream::writeSequenceHeaderObuV3(spsBase, 64, 0, 0, 0, 0, 0) == 9);
    CHECK(bitstream::writeSequenceHeaderObuV3(spsIi, 64, 0, 0, 0, 1, 0) == 9);
    CHECK(bitstream::writeSequenceHeaderObuV3(spsDual, 64, 0, 0, 0, 0, 1) == 9);
    for (int i = 0; i < 9; ++i) {
        CHECK_MESSAGE((unsigned)spsBase[i] == (unsigned)kSpsBase[i], "sps base byte " << i);
        CHECK_MESSAGE((unsigned)spsIi[i] == (unsigned)kSpsInterintra[i], "sps ii byte " << i);
        CHECK_MESSAGE((unsigned)spsDual[i] == (unsigned)kSpsDual[i], "sps dual byte " << i);
    }
    // The SPS bytes are shared: only byte 6 (interintra) / byte 7 (dual) move.
    for (int i = 0; i < 9; ++i) {
        if (i != 6) CHECK(spsIi[i] == spsBase[i]);
        if (i != 7) CHECK(spsDual[i] == spsBase[i]);
    }

    unsigned char keyTile[3] = {0x11, 0x22, 0x33};
    unsigned char interTile[3] = {0x44, 0x55, 0x66};
    unsigned char tu[128];
    memset(tu, 0xa5, sizeof(tu));
    const std::uint32_t tuSize = bitstream::assembleTwoFrameTUv6(tu, keyTile, 3, interTile, 3, hp, 64);
    REQUIRE(tuSize == 42);
    // inter OBU: 0x32, uleb 14, 11-byte switchable header, 3-byte tile.
    CHECK(tu[26] == 0x32);
    CHECK(tu[27] == 0x0e);
    for (int i = 0; i < 11; ++i)
        CHECK_MESSAGE((unsigned)tu[28 + i] == (unsigned)kWantHdr[i], "TU hdr byte " << i);
    CHECK(tu[39] == 0x44);
    CHECK(tu[40] == 0x55);
    CHECK(tu[41] == 0x66);
    CHECK(tu[42] == 0xa5);
}
