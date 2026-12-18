// P4-1: header parameterization - StreamConfig/FrameConfig -> l7 carriers,
// the generic SPS/frame-header/OBU/stream writers, the zero-invention oracle
// over all 21 committed artifacts, and the new-cell replay against the
// independent svtd_p4 walk in tools/golden_gen/expected_p4hdr.txt.
//
// The oracle is zero-invention: every StreamConfig/FrameConfig field is
// PARSED from the committed header bytes by an independent bit reader below
// (there is no per-artifact config table). Any bit pattern outside the P4-1
// supported surface makes the parse fail loudly. The parsed config is then
// re-encoded through bitstream::writeSequenceHeaderObu /
// writeFrameHeaderObu / assembleStream and must reproduce the committed bytes
// byte-for-byte.
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "bitstream.h"
#include "header_symbols.h"
#include "stream_writer.h"

namespace {

// ---------------------------------------------------------------------------
// Independent bit reader + spec-walk parser (the zero-invention oracle's
// decode side; the l7/l8 headers are never consulted for field values).
// ---------------------------------------------------------------------------
struct ParseFail {
    std::string msg;
};
[[noreturn]] void fail(const std::string& m) { throw ParseFail{m}; }

struct BitReader {
    const std::uint8_t* p = nullptr;
    std::size_t nbytes = 0;
    std::size_t bitpos = 0;
    BitReader(const std::uint8_t* d, std::size_t n) : p(d), nbytes(n) {}
    int bit() {
        if (bitpos >= nbytes * 8) fail("bit read past end of header");
        const int v = (p[bitpos >> 3] >> (7 - (bitpos & 7))) & 1;
        ++bitpos;
        return v;
    }
    int bits(int n) {
        int v = 0;
        for (int i = 0; i < n; ++i) v = (v << 1) | bit();
        return v;
    }
};

int msbOf(int n) {
    int k = 0;
    while ((n >> k) > 1) ++k;
    return k;
}

std::size_t readUleb(const std::uint8_t* d, std::size_t n, std::size_t* pos) {
    std::uint64_t v = 0;
    int s = 0;
    while (true) {
        if (*pos >= n) fail("uleb past end");
        const std::uint8_t x = d[(*pos)++];
        v |= (std::uint64_t)(x & 0x7f) << s;
        if (!(x & 0x80)) break;
        s += 7;
        if (s > 56) fail("uleb too long");
    }
    return (std::size_t)v;
}

struct Obu {
    int type = 0;
    std::vector<std::uint8_t> payload;
    std::vector<std::uint8_t> full;  // header + uleb + payload
};

std::vector<Obu> parseObus(const std::vector<std::uint8_t>& b) {
    std::vector<Obu> out;
    std::size_t pos = 0;
    while (pos < b.size()) {
        const std::size_t start = pos;
        if (pos >= b.size()) fail("truncated obu header");
        const std::uint8_t h = b[pos++];
        if ((h & 0x80) != 0) fail("obu forbidden bit set");
        if ((h & 0x01) != 0) fail("obu reserved bit set");
        const int type = (h >> 3) & 0x0f;
        if ((h & 0x04) != 0) fail("obu extension not supported");
        if ((h & 0x02) == 0) fail("obu without size not supported");
        const std::size_t sz = readUleb(b.data(), b.size(), &pos);
        if (pos + sz > b.size()) fail("obu payload past end");
        Obu o;
        o.type = type;
        o.payload.assign(b.begin() + (std::ptrdiff_t)pos, b.begin() + (std::ptrdiff_t)(pos + sz));
        o.full.assign(b.begin() + (std::ptrdiff_t)start, b.begin() + (std::ptrdiff_t)(pos + sz));
        pos += sz;
        out.push_back(std::move(o));
    }
    return out;
}

// ---- GM recenter/primitive inverse (aom bitreader math, independent) ------
std::uint16_t invRecenterNonneg(std::uint16_t r, std::uint16_t s) {
    // Inverse of recenter_nonneg(r, v): v=0..n-1 -> s.
    if (s == 0) return r;
    if (s > (std::uint16_t)(r << 1)) return s;
    if (s & 1) return (std::uint16_t)(r - ((s + 1) >> 1));
    return (std::uint16_t)(r + (s >> 1));
}
std::uint16_t unrecenterFiniteNonneg(std::uint16_t n, std::uint16_t r, std::uint16_t s) {
    if ((r << 1) <= n) return invRecenterNonneg(r, s);
    const std::uint16_t r2 = (std::uint16_t)(n - 1 - r);
    const std::uint16_t v2 = invRecenterNonneg(r2, s);
    return (std::uint16_t)(n - 1 - v2);
}
int readQuniform(BitReader& r, int n) {
    if (n <= 1) return 0;
    const int l = msbOf(n - 1) + 1;
    const int m = (1 << l) - n;
    const int val = r.bits(l - 1);
    if (val < m) return val;
    const int x = r.bit();
    return m + ((val - m) << 1) + x;
}
int readSubexpfin(BitReader& r, int n, int k) {
    int i = 0, mk = 0;
    while (true) {
        const int b = i ? k + i - 1 : k;
        const int a = 1 << b;
        if (n <= mk + 3 * a) return mk + readQuniform(r, n - mk);
        const int t = r.bit();
        if (t) {
            ++i;
            mk += a;
        } else {
            return mk + r.bits(b);
        }
    }
}
int readSignedRefsubexpfin(BitReader& r, int n, int k, int ref) {
    const int refP = ref + n - 1;
    const int scaledN = 2 * n - 1;
    const int sym = readSubexpfin(r, scaledN, k);
    const int vP = (int)unrecenterFiniteNonneg((std::uint16_t)scaledN, (std::uint16_t)refP,
                                               (std::uint16_t)sym);
    return vP - (n - 1);
}

// ---- SPS parse -------------------------------------------------------------
void parseSps(const std::vector<std::uint8_t>& pl, bitstream::StreamConfig* sc) {
    BitReader r(pl.data(), pl.size());
    const int profile = r.bits(3);
    if (profile != 0) fail("SPS profile != MAIN (outside P4-1 surface)");
    sc->profile = profile;
    sc->stillPicture = r.bit();
    if (r.bit() != 0) fail("reduced_still_picture_header != 0");
    if (r.bit() != 0) fail("timing_info_present != 0");
    if (r.bit() != 0) fail("initial_display_delay_present != 0");
    if (r.bits(5) != 0) fail("operating_points_cnt_minus_1 != 0");
    if (r.bits(12) != 0) fail("op_idc != 0");
    const int levelIdx = r.bits(5);
    const int levelMajor = (levelIdx >> 2) + 2;
    const int levelMinor = levelIdx & 3;
    // P4-2: StreamConfig carries the reference static_config.level encoding
    // (major*10+minor); the parsed level is re-fed explicitly so the 21
    // committed artifacts keep their level bits without a timing_info parse.
    sc->level = levelMajor * 10 + levelMinor;
    if (levelMajor > 3) fail("tier bit (level > 3.3) outside the 21-artifact oracle");
    const int fwb = r.bits(4) + 1;
    const int fhb = r.bits(4) + 1;
    sc->maxWidth = r.bits(fwb) + 1;
    sc->maxHeight = r.bits(fhb) + 1;
    if (r.bit() != 0) fail("frame_id_numbers_present_flag != 0");
    if (r.bit() != 0) fail("sb_size_is_128 != 0");
    if (r.bit() != 1) fail("filter_intra_level != 1");
    if (r.bit() != 1) fail("enable_intra_edge_filter != 1");
    sc->enableInterintraCompound = r.bit();
    sc->enableMaskedCompound = r.bit();
    sc->enableWarpedMotion = r.bit();
    sc->enableDualFilter = r.bit();
    if (r.bit() != 0) fail("enable_order_hint != 0");
    if (r.bit() != 1) fail("seq_force_screen_content_tools != 2");
    if (r.bit() != 1) fail("seq_force_integer_mv != 2");
    sc->enableSuperres = r.bit();
    if (r.bit() != 0) fail("cdef_level != 0");
    if (r.bit() != 0) fail("enable_restoration != 0");
    // color_config
    if (r.bit() != 0) fail("high_bitdepth != 0 (10/12-bit is P4-10)");
    sc->monochrome = r.bit();
    if (r.bit() != 0) fail("color_description_present != 0");
    if (r.bit() != 1) fail("color_range != 1");
    sc->colorRange = 1;
    if (!sc->monochrome) {
        sc->chromaSamplePosition = r.bits(2);
        if (sc->chromaSamplePosition != 0) fail("chroma_sample_position != UNKNOWN");
        if (r.bit() != 0) fail("separate_uv_delta_q != 0");
    }
    if (r.bit() != 0) fail("film_grain_params_present != 0");
    // trailing bits: 0x80 when byte aligned, else a 1 then zeros to boundary
    if ((r.bitpos & 7) == 0) {
        if (r.bits(8) != 0x80) fail("SPS trailing bits != 0x80");
    } else {
        if (r.bit() != 1) fail("SPS trailing 1 bit missing");
        while (r.bitpos & 7) {
            if (r.bit() != 0) fail("SPS trailing pad nonzero");
        }
    }
    if (r.bitpos != pl.size() * 8) fail("SPS trailing bytes after trailing bits");
    // Until the frame header is parsed the frame dims are the SPS max dims
    // (the committed artifacts are all frame == max dims).
    sc->width = sc->maxWidth;
    sc->height = sc->maxHeight;
}

// ---- frame header parse ----------------------------------------------------
struct ParsedFrame {
    bitstream::FrameConfig fc;
    std::vector<std::uint8_t> headerBytes;
    std::vector<std::uint8_t> tile;
};

void readGlobalMotion(BitReader& r, int allowHp, bitstream::FrameConfig* fc) {
    for (int frame = 1; frame <= 7; ++frame) {
        const int g = r.bit();
        int type = 0;
        if (g) {
            if (r.bit()) {
                type = 2;  // ROTZOOM
            } else {
                type = r.bit() ? 1 : 3;  // TRANSLATION / AFFINE
            }
        }
        int wm[6] = {0, 0, 1 << 16, 0, 0, 1 << 16};  // default_warp_params (IDENTITY)
        if (type >= 2) {
            const int v2 = readSignedRefsubexpfin(r, HD_GM_ALPHA_MAX + 1,
                                                  HD_SUBEXPFIN_K, 0);
            const int v3 = readSignedRefsubexpfin(r, HD_GM_ALPHA_MAX + 1,
                                                  HD_SUBEXPFIN_K, 0);
            wm[2] = (v2 + (1 << 15)) << 1;
            wm[3] = v3 << 1;
        }
        if (type >= 3) {
            const int v4 = readSignedRefsubexpfin(r, HD_GM_ALPHA_MAX + 1,
                                                  HD_SUBEXPFIN_K, 0);
            const int v5 = readSignedRefsubexpfin(r, HD_GM_ALPHA_MAX + 1,
                                                  HD_SUBEXPFIN_K, 0);
            wm[4] = v4 << 1;
            wm[5] = (v5 + (1 << 15)) << 1;
        }
        if (type >= 1) {
            const int transBits = (type == 1) ? HD_GM_ABS_TRANS_ONLY_BITS - !allowHp
                                              : HD_GM_ABS_TRANS_BITS;
            const int transPrec = (type == 1) ? HD_GM_TRANS_ONLY_PREC_DIFF + !allowHp
                                              : HD_GM_TRANS_PREC_DIFF;
            const int t0 = readSignedRefsubexpfin(r, (1 << transBits) + 1,
                                                  HD_SUBEXPFIN_K, 0);
            const int t1 = readSignedRefsubexpfin(r, (1 << transBits) + 1,
                                                  HD_SUBEXPFIN_K, 0);
            wm[0] = t0 << transPrec;
            wm[1] = t1 << transPrec;
        }
        fc->gmWmtype[frame] = type;
        for (int k = 0; k < 6; ++k) fc->gmWmmat[frame][k] = wm[k];
    }
}

ParsedFrame parseFrameHeader(const std::vector<std::uint8_t>& payload,
                             bitstream::StreamConfig* sc) {
    ParsedFrame out;
    BitReader r(payload.data(), payload.size());
    bitstream::FrameConfig& fc = out.fc;
    if (r.bit() != 0) fail("show_existing_frame != 0");
    const int ft = r.bits(2);
    if (ft != 0 && ft != 1) fail("frame_type not KEY/INTER (outside P4-1 surface)");
    fc.frameType = ft;
    if (r.bit() != 1) fail("show_frame != 1");
    fc.showFrame = 1;
    if (ft != 0) {
        if (r.bit() != 0) fail("error_resilient_mode != 0");
    }
    if (r.bit() != 0) fail("disable_cdf_update != 0");
    if (r.bit() != 0) fail("allow_screen_content_tools != 0");
    const int fso = r.bit();
    int primaryRef = 7;
    if (ft == 0) {
        // no primary_ref_frame for the intra-only walk
    } else if (ft == 1) {
        primaryRef = r.bits(3);
        if (primaryRef != 7) fail("primary_ref_frame != PRIMARY_REF_NONE (outside P4-1 surface)");
    }
    if (ft == 1) {
        fc.refreshFrameMask = r.bits(8);
        for (int i = 0; i < 7; ++i) fc.refDpbIndex[i] = r.bits(3);
    }
    // frame size (write_frame_size; fso == 0 for every committed artifact)
    int fw = sc->maxWidth, fh = sc->maxHeight;
    if (fso) {
        if (sc->maxWidth != 0 && (sc->maxWidth > 64 || sc->maxHeight > 64))
            fail("fso=1 with multi-SB max dims outside the oracle surface");
        const int fwb = msbOf(sc->maxWidth);
        const int fhb = msbOf(sc->maxHeight);
        fw = r.bits(fwb + 1) + 1;
        fh = r.bits(fhb + 1) + 1;
    }
    int denom = 8;
    if (sc->enableSuperres) {
        if (r.bit()) {
            denom = 9 + r.bits(3);
        }
    }
    int rw = fw, rh = fh;
    const int renderDiff = r.bit();
    if (renderDiff) {
        rw = r.bits(16) + 1;
        rh = r.bits(16) + 1;
    }
    const int expectFso = (fw != sc->maxWidth || fh != sc->maxHeight || rw != fw || rh != fh) ? 1 : 0;
    if (fso != expectFso) fail("frame_size_override_flag inconsistent with dims/render");
    if (sc->maxWidth > 64 || sc->maxHeight > 64)
        fail("multi-SB frame outside the zero-invention oracle surface");
    // all frames in the committed streams share one geometry
    sc->width = fw;
    sc->height = fh;
    sc->renderWidth = rw;
    sc->renderHeight = rh;
    sc->superresDenominator = denom;
    if (ft == 1) {
        fc.allowHighPrecisionMv = r.bit();
        if (r.bit()) {
            fc.interpolationFilter = 4;  // SWITCHABLE
        } else {
            fc.interpolationFilter = r.bits(2);
        }
        fc.isMotionModeSwitchable = r.bit();
        // use_ref_frame_mvs: enable_ref_frame_mvs/order_hint are 0 -> absent.
    }
    if (r.bit() != 1) fail("refresh_frame_context != DISABLED");
    if (r.bit() != 1) fail("uniform_tile_spacing_flag != 1");
    fc.baseQIdx = r.bits(8);
    if (r.bit() != 0) fail("delta_q Y != 0");
    if (!sc->monochrome) {
        if (r.bit() != 0) fail("delta_q U dc != 0");
        if (r.bit() != 0) fail("delta_q U ac != 0");
    }
    if (r.bit() != 0) fail("using_qmatrix != 0");
    if (r.bit() != 0) fail("segmentation_enabled != 0");
    const int codedLossless = fc.baseQIdx == 0;
    if (fc.baseQIdx > 0) {
        if (r.bit() != 0) fail("delta_q_present != 0");
    }
    const int allLossless = codedLossless && denom == 8 && !sc->enableSuperres;
    if (!allLossless && !codedLossless) {
        if (r.bits(6) != 0) fail("loop_filter_level[0] != 0");
        if (r.bits(6) != 0) fail("loop_filter_level[1] != 0");
        if (r.bits(3) != 0) fail("loop_filter_sharpness != 0");
        if (r.bit() != 0) fail("loop_filter_delta_enabled != 0");
        // cdef_level / enable_restoration are 0 -> absent
    }
    if (!codedLossless) {
        // P4-3b: tx_mode_select is live in the header (artifact B carries 1).
        fc.txModeSelect = r.bit();
    }
    if (ft == 1) {
        fc.referenceMode = r.bit() ? 2 : 0;
        if (sc->enableWarpedMotion) fc.allowWarpedMotion = r.bit();
    }
    if (r.bit() != 1) fail("reduced_tx_set != 1");
    if (ft == 1) readGlobalMotion(r, fc.allowHighPrecisionMv, &fc);
    const std::size_t hdrBytes = (r.bitpos + 7) / 8;
    while (r.bitpos < hdrBytes * 8) {
        if (r.bit() != 0) fail("nonzero pad bit after the frame header");
    }
    if (hdrBytes > payload.size()) fail("frame header longer than the OBU payload");
    out.headerBytes.assign(payload.begin(), payload.begin() + (std::ptrdiff_t)hdrBytes);
    out.tile.assign(payload.begin() + (std::ptrdiff_t)hdrBytes, payload.end());
    return out;
}

std::string repoSrcDir() {
    const std::string f = __FILE__;
    return f.substr(0, f.find_last_of("/\\") + 1);
}
bool readFile(const std::string& path, std::vector<std::uint8_t>* out) {
    FILE* fp = nullptr;
    fopen_s(&fp, path.c_str(), "rb");
    if (!fp) return false;
    std::fseek(fp, 0, SEEK_END);
    const long n = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    out->resize((std::size_t)n);
    const std::size_t rd = (n > 0) ? std::fread(out->data(), 1, (std::size_t)n, fp) : 0;
    std::fclose(fp);
    return rd == (std::size_t)n;
}

// The independent svtd_p4 new-cell table (mirrors svtd_p4_drive in
// tools/golden_gen/composition.c; the two are written separately so the
// golden is an independent walk, not the port replayed against itself).
struct NewCell {
    std::string id;
    bitstream::StreamConfig sc;
    std::vector<bitstream::FrameConfig> frames;
    std::vector<std::vector<std::uint8_t>> tiles;
};

bitstream::FrameConfig kfCfg(int q) {
    bitstream::FrameConfig f{};
    f.frameType = 0;
    f.baseQIdx = q;
    return f;
}

std::vector<NewCell> newCells() {
    std::vector<NewCell> cells;
    auto add = [&](const std::string& id, bitstream::StreamConfig sc,
                   std::vector<bitstream::FrameConfig> frames,
                   std::vector<std::vector<std::uint8_t>> tiles) {
        NewCell c;
        c.id = id;
        c.sc = sc;
        c.frames = std::move(frames);
        c.tiles = std::move(tiles);
        cells.push_back(std::move(c));
    };
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        add("kf_128x64_q100", sc, {kfCfg(100)}, {{0x11, 0x22, 0x33}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 192; sc.height = 128; sc.maxWidth = 192; sc.maxHeight = 128;
        add("kf_192x128_q100", sc, {kfCfg(100)}, {{0x44, 0x55}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 176; sc.height = 144; sc.maxWidth = 176; sc.maxHeight = 144;
        add("kf_176x144_q100", sc, {kfCfg(100)}, {{0x66, 0x77, 0x88, 0x99}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        sc.renderWidth = 96; sc.renderHeight = 48;
        add("kf_128x64_render96x48_q100", sc, {kfCfg(100)}, {{0xaa}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        sc.enableSuperres = 1; sc.superresDenominator = 9;
        add("kf_128x64_sr9_q100", sc, {kfCfg(100)}, {{0x0a, 0x0b}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        sc.enableSuperres = 1; sc.superresDenominator = 12;
        add("kf_128x64_sr12_q100", sc, {kfCfg(100)}, {{0x0c}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        sc.enableSuperres = 1; sc.superresDenominator = 16;
        add("kf_128x64_sr16_q100", sc, {kfCfg(100)}, {{0x10}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        sc.enableSuperres = 1; sc.superresDenominator = 8;
        add("kf_128x64_sr8_on_q100", sc, {kfCfg(100)}, {{0x08}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        sc.monochrome = 1;
        add("kf_128x64_mono_q100", sc, {kfCfg(100)}, {{0x9a, 0x9b}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 64; sc.height = 64; sc.maxWidth = 64; sc.maxHeight = 64;
        add("kf_64x64_420_q0", sc, {kfCfg(0)}, {{0x00, 0x01}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 128; sc.height = 64; sc.maxWidth = 128; sc.maxHeight = 64;
        sc.stillPicture = 0;
        add("kf2_128x64_q100", sc, {kfCfg(100), kfCfg(100)},
            {{0x21, 0x22}, {0x23}});
    }
    {
        bitstream::StreamConfig sc{};
        sc.width = 176; sc.height = 144; sc.maxWidth = 176; sc.maxHeight = 144;
        sc.monochrome = 1;
        add("kf_176x144_mono_q100", sc, {kfCfg(100)}, {{0x4d}});
    }
    {
        // P4-2: SPS max dims 1280x720 with explicit level 4.0 (level = 40 ->
        // seq_level_idx 8, tier 0) and a 64x64 frame (fso = 1). Auto derivation
        // at 30 fps would pick 3.1; the explicit input pins 4.0.
        bitstream::StreamConfig sc{};
        sc.width = 64; sc.height = 64; sc.maxWidth = 1280; sc.maxHeight = 720;
        sc.level = 40;
        add("kf_sps720p_64x64_q100", sc, {kfCfg(100)}, {{0xab, 0xcd}});
    }
    return cells;
}

}  // namespace

// ---------------------------------------------------------------------------
// Builder tests: StreamConfig/FrameConfig -> l7 carriers.
// ---------------------------------------------------------------------------
TEST_CASE("P4-1: buildSeqHeader maps StreamConfig onto HdrSeqHeader") {
    {
        bitstream::StreamConfig sc{};
        entropy::HdrSeqHeader sh{};
        REQUIRE(bitstream::buildSeqHeader(sc, &sh) == 1);
        CHECK(sh.profile == entropy::HD_MAIN_PROFILE);
        CHECK(sh.encoder_bit_depth == entropy::HD_EB_EIGHT_BIT);
        CHECK(sh.color_primaries == 2);
        CHECK(sh.transfer_characteristics == 2);
        CHECK(sh.matrix_coefficients == 2);
        CHECK(sh.color_range == 1);
        CHECK(sh.chroma_sample_position == 0);
        CHECK(sh.chroma_u_dc_qindex_offset == 0);
        CHECK(sh.chroma_u_ac_qindex_offset == 0);
        CHECK(sh.chroma_v_dc_qindex_offset == 0);
        CHECK(sh.chroma_v_ac_qindex_offset == 0);
        CHECK(sh.subsampling_x == 1);
        CHECK(sh.subsampling_y == 1);
        CHECK(sh.monochrome == 0);
        CHECK(sh.still_picture == 1);
        CHECK(sh.reduced_still_picture_header == 0);
        CHECK(sh.max_frame_width == 64);
        CHECK(sh.max_frame_height == 64);
        CHECK(sh.frame_id_numbers_present_flag == 0);
        CHECK(sh.sb_size_is_128 == 0);
        CHECK(sh.filter_intra_level == 1);
        CHECK(sh.enable_intra_edge_filter == 1);
        CHECK(sh.enable_interintra_compound == 0);
        CHECK(sh.enable_masked_compound == 0);
        CHECK(sh.enable_warped_motion == 0);
        CHECK(sh.enable_dual_filter == 0);
        CHECK(sh.enable_order_hint == 0);
        CHECK(sh.enable_jnt_comp == 0);
        CHECK(sh.enable_ref_frame_mvs == 0);
        CHECK(sh.order_hint_bits == 0);
        CHECK(sh.seq_force_screen_content_tools == 2);
        CHECK(sh.seq_force_integer_mv == 2);
        CHECK(sh.enable_superres == 0);
        CHECK(sh.cdef_level == 0);
        CHECK(sh.enable_restoration == 0);
        CHECK(sh.film_grain_params_present == 0);
        CHECK(sh.decoder_model_info_present_flag == 0);
        CHECK(sh.initial_display_delay_present_flag == 0);
        CHECK(sh.op_idc == 0);
        CHECK(sh.level_major == 2);
        CHECK(sh.level_minor == 0);
    }
    {
        bitstream::StreamConfig sc{};
        sc.maxWidth = 128; sc.maxHeight = 64; sc.width = 128; sc.height = 64;
        sc.stillPicture = 0;
        sc.monochrome = 1;
        sc.enableMaskedCompound = 1;
        sc.enableWarpedMotion = 1;
        sc.enableInterintraCompound = 1;
        sc.enableDualFilter = 1;
        sc.enableSuperres = 1;
        sc.level = 40;  // P4-2: explicit static_config.level 4.0
        entropy::HdrSeqHeader sh{};
        REQUIRE(bitstream::buildSeqHeader(sc, &sh) == 1);
        CHECK(sh.max_frame_width == 128);
        CHECK(sh.max_frame_height == 64);
        // derived frame_size_bits (the fso=1 walk reads them): 128 -> 7,
        // 64 -> 6; non-power-of-two 192 -> 8 (msb 7 + bump), 144 -> 8.
        CHECK(sh.frame_width_bits == 7);
        CHECK(sh.frame_height_bits == 6);
        CHECK(sh.still_picture == 0);
        CHECK(sh.monochrome == 1);
        CHECK(sh.subsampling_x == 0);
        CHECK(sh.subsampling_y == 0);
        CHECK(sh.enable_masked_compound == 1);
        CHECK(sh.enable_warped_motion == 1);
        CHECK(sh.enable_interintra_compound == 1);
        CHECK(sh.enable_dual_filter == 1);
        CHECK(sh.enable_superres == 1);
        CHECK(sh.level_major == 4);
        CHECK(sh.level_minor == 0);
    }
    {
        // Non-power-of-two max dims: msb bump (192 -> 8 bits, 144 -> 8).
        bitstream::StreamConfig sc{};
        sc.maxWidth = 192; sc.maxHeight = 144; sc.width = 192; sc.height = 144;
        entropy::HdrSeqHeader sh{};
        REQUIRE(bitstream::buildSeqHeader(sc, &sh) == 1);
        CHECK(sh.frame_width_bits == 8);
        CHECK(sh.frame_height_bits == 8);
    }
    // Supported HBD surface (P4-10): 10-bit MAIN 4:2:0 is admitted; 12-bit
    // MAIN is not an AV1 profile cell and is rejected loudly (return 0).
    {
        entropy::HdrSeqHeader sh{};
        bitstream::StreamConfig sc{};
        sc.encoderBitDepth = 10;
        CHECK(bitstream::buildSeqHeader(sc, &sh) == 1);
        sc.encoderBitDepth = 12;
        CHECK(bitstream::buildSeqHeader(sc, &sh) == 0);
        sc = bitstream::StreamConfig{};
        sc.profile = 1;
        CHECK(bitstream::buildSeqHeader(sc, &sh) == 0);
        sc = bitstream::StreamConfig{};
        sc.tileColsLog2 = 1;
        CHECK(bitstream::buildSeqHeader(sc, &sh) == 0);
        sc = bitstream::StreamConfig{};
        sc.maxWidth = 32;  // smaller than the frame width
        CHECK(bitstream::buildSeqHeader(sc, &sh) == 0);
        sc = bitstream::StreamConfig{};
        sc.enableSuperres = 1; sc.superresDenominator = 17;
        CHECK(bitstream::buildSeqHeader(sc, &sh) == 0);
        sc = bitstream::StreamConfig{};
        sc.renderWidth = 100; sc.renderHeight = 60;
        CHECK(bitstream::buildSeqHeader(sc, &sh) == 1);
    }
}

TEST_CASE("P4-1: buildFramePcs maps StreamConfig/FrameConfig onto HdrPcs") {
    {
        bitstream::StreamConfig sc{};
        bitstream::FrameConfig fc{};
        entropy::HdrSeqHeader sh{};
        entropy::HdrAv1Common cm{};
        entropy::HdrPcs pcs{};
        REQUIRE(bitstream::buildFramePcs(sc, fc, &sh, &cm, &pcs) == 1);
        REQUIRE(pcs.scs == &sh);
        REQUIRE(pcs.av1_cm == &cm);
        CHECK(cm.frm_size.frame_width == 64);
        CHECK(cm.frm_size.frame_height == 64);
        CHECK(cm.frm_size.superres_upscaled_width == 64);
        CHECK(cm.frm_size.superres_upscaled_height == 64);
        CHECK(cm.frm_size.render_width == 64);
        CHECK(cm.frm_size.render_height == 64);
        CHECK(cm.frm_size.superres_denominator == 8);
        CHECK(cm.mi_cols == 16);
        CHECK(cm.mi_rows == 16);
        CHECK(pcs.log2_sb_size == 4);
        CHECK(pcs.log2_tile_cols == 0);
        CHECK(pcs.log2_tile_rows == 0);
        CHECK(pcs.frame_resize_enabled == 0);
        CHECK(pcs.monochrome == 0);
        CHECK(pcs.allow_comp_inter_inter == 0);
        CHECK(pcs.refresh_frame_context == 0);
        CHECK(pcs.frm_hdr.frame_type == entropy::HD_KEY_FRAME);
        CHECK(pcs.frm_hdr.show_frame == 1);
        CHECK(pcs.frm_hdr.show_existing_frame == 0);
        CHECK(pcs.frm_hdr.error_resilient_mode == 0);
        CHECK(pcs.frm_hdr.disable_cdf_update == 0);
        CHECK(pcs.frm_hdr.allow_screen_content_tools == 0);
        CHECK(pcs.frm_hdr.force_integer_mv == 0);
        CHECK(pcs.frm_hdr.allow_high_precision_mv == 0);
        CHECK(pcs.frm_hdr.is_motion_mode_switchable == 0);
        CHECK(pcs.frm_hdr.reference_mode == 0);
        CHECK(pcs.frm_hdr.allow_warped_motion == 0);
        CHECK(pcs.frm_hdr.tx_mode == entropy::HD_TX_MODE_LARGEST);
        CHECK(pcs.frm_hdr.reduced_tx_set == 1);
        CHECK(pcs.frm_hdr.coded_lossless == 0);
        CHECK(pcs.frm_hdr.all_lossless == 0);
        CHECK(pcs.frm_hdr.quantization_params.base_q_idx == 100);
        CHECK(pcs.frm_hdr.quantization_params.using_qmatrix == 0);
        CHECK(pcs.frm_hdr.delta_q_params.delta_q_present == 0);
        CHECK(pcs.frm_hdr.loop_filter_params.filter_level[0] == 0);
        CHECK(pcs.frm_hdr.loop_filter_params.filter_level[1] == 0);
        CHECK(pcs.frm_hdr.loop_filter_params.sharpness_level == 0);
        CHECK(pcs.frm_hdr.loop_filter_params.mode_ref_delta_enabled == 0);
        CHECK(pcs.frm_hdr.segmentation_params.segmentation_enabled == 0);
    }
    {
        bitstream::StreamConfig sc{};
        sc.stillPicture = 0;
        bitstream::FrameConfig fc{};
        fc.frameType = 1;
        fc.refreshFrameMask = 0x04;
        for (int i = 0; i < 7; ++i) fc.refDpbIndex[i] = i == 3 ? 1 : 0;
        fc.referenceMode = 2;
        fc.allowHighPrecisionMv = 1;
        fc.isMotionModeSwitchable = 1;
        fc.allowWarpedMotion = 1;
        fc.interpolationFilter = 4;
        fc.gmWmtype[1] = 2;
        fc.gmWmmat[1][2] = 65418;
        entropy::HdrSeqHeader sh{};
        entropy::HdrAv1Common cm{};
        entropy::HdrPcs pcs{};
        REQUIRE(bitstream::buildFramePcs(sc, fc, &sh, &cm, &pcs) == 1);
        CHECK(pcs.allow_comp_inter_inter == 1);
        CHECK(pcs.frm_hdr.frame_type == entropy::HD_INTER_FRAME);
        CHECK(pcs.frm_hdr.primary_ref_frame == HD_PRIMARY_REF_NONE);
        CHECK(pcs.refresh_frame_mask == 0x04);
        CHECK(pcs.ref_dpb_index[0] == 0);
        CHECK(pcs.ref_dpb_index[3] == 1);
        CHECK(pcs.frm_hdr.reference_mode == 2);
        CHECK(pcs.frm_hdr.allow_high_precision_mv == 1);
        CHECK(pcs.frm_hdr.is_motion_mode_switchable == 1);
        CHECK(pcs.frm_hdr.allow_warped_motion == 1);
        CHECK(pcs.frm_hdr.interpolation_filter == 4);
        CHECK(pcs.global_motion[1].wmtype == (entropy::TransformationType)2);
        CHECK(pcs.global_motion[1].wmmat[2] == 65418);
        CHECK(pcs.global_motion[2].wmtype == (entropy::TransformationType)0);
        // IDENTITY refs: wmmat is not written by writeGlobalMotionParams and
        // the FrameConfig default (zero) is carried through unchanged.
        CHECK(pcs.global_motion[2].wmmat[2] == 0);
    }
    // q0 lossless derivation: coded_lossless = base_q == 0; all_lossless also
    // requires superres unscaled (md_config_process.c:1024).
    {
        bitstream::StreamConfig sc{};
        bitstream::FrameConfig fc{};
        fc.baseQIdx = 0;
        entropy::HdrSeqHeader sh{};
        entropy::HdrAv1Common cm{};
        entropy::HdrPcs pcs{};
        REQUIRE(bitstream::buildFramePcs(sc, fc, &sh, &cm, &pcs) == 1);
        CHECK(pcs.frm_hdr.coded_lossless == 1);
        CHECK(pcs.frm_hdr.all_lossless == 1);
        sc.enableSuperres = 1;
        sc.superresDenominator = 12;
        REQUIRE(bitstream::buildFramePcs(sc, fc, &sh, &cm, &pcs) == 1);
        CHECK(pcs.frm_hdr.coded_lossless == 1);
        CHECK(pcs.frm_hdr.all_lossless == 0);
        CHECK(cm.frm_size.frame_width == 43);  // (64*8 + 12/2)/12 = 518/12
    }
}

TEST_CASE("P4-1: coded geometry derives from the superres denominator (range-enumerated)") {
    // The reference formula (super_res.c:41-56): width only; height unchanged;
    // scaled = max((w*8 + denom/2)/denom, min(16, w)).
    static const int widths[] = {8, 16, 64, 128, 176, 192, 640, 1280};
    for (int wi = 0; wi < 8; ++wi) {
        const int w = widths[wi];
        for (int d = 8; d <= 16; ++d) {
            bitstream::StreamConfig sc{};
            sc.width = w;
            sc.height = 48;
            sc.maxWidth = w;
            sc.maxHeight = 48;
            sc.enableSuperres = (d != 8) ? 1 : 0;
            sc.superresDenominator = d;
            int want = w;
            if (d != 8) {
                const int minDim = w < 16 ? w : 16;
                want = (w * 8 + d / 2) / d;
                if (want < minDim) want = minDim;
            }
            CHECK_EQ(bitstream::codedWidth(sc), want);
            CHECK_EQ(bitstream::codedHeight(sc), 48);
        }
    }
    // superres enabled with denominator 8 is unscaled.
    bitstream::StreamConfig sc{};
    sc.width = 128;
    sc.maxWidth = 128;
    sc.enableSuperres = 1;
    sc.superresDenominator = 8;
    CHECK_EQ(bitstream::codedWidth(sc), 128);
}

// ---------------------------------------------------------------------------
// The zero-invention oracle: all 21 committed artifacts, parsed config ->
// generic writer -> byte-identical SPS / frame headers / full stream.
// ---------------------------------------------------------------------------
TEST_CASE("P4-1: zero-invention oracle re-encodes all 21 artifacts' headers byte-identically") {
    static const char* kArtifacts[] = {
        "structural_keyframe.obu",
        "structural_keyframe_d4.obu",
        "structural_keyframe_d8.obu",
        "structural_keyframe_d16.obu",
        "structural_keyframe_d64.obu",
        "structural_keyframe_color4.obu",
        "structural_keyframe_color8.obu",
        "structural_keyframe_color16.obu",
        "structural_keyframe_color32.obu",
        "structural_inter_64.obu",
        "structural_inter_64_g32.obu",
        "structural_inter_search64.obu",
        "structural_inter_search64_g32.obu",
        "structural_inter_search64_compound.obu",
        "structural_inter_search64_masked.obu",
        "structural_inter_search64_obmc.obu",
        "structural_inter_search64_warped.obu",
        "structural_inter_search64_gm.obu",
        "structural_inter_search64_gm_rot.obu",
        "structural_inter_search64_ifs.obu",
        "structural_inter_search64_interintra.obu",
    };
    const std::string dir = repoSrcDir() + "goldens/";
    int artifactCount = 0;
    for (const char* name : kArtifacts) {
        CAPTURE(name);
        std::vector<std::uint8_t> orig;
        REQUIRE(readFile(dir + name, &orig));
        std::vector<Obu> obus;
        try {
            obus = parseObus(orig);
        } catch (const ParseFail& e) {
            FAIL("OBU parse: " << e.msg);
        }
        bitstream::StreamConfig sc{};
        bool haveSps = false;
        std::vector<Obu> frameObus;
        std::vector<std::uint8_t> spsFull;
        for (const Obu& o : obus) {
            try {
                if (o.type == bitstream::OBU_TEMPORAL_DELIMITER) {
                    CHECK(o.full.size() == 2);
                } else if (o.type == bitstream::OBU_SEQUENCE_HEADER) {
                    if (haveSps) fail("duplicate SPS");
                    parseSps(o.payload, &sc);
                    spsFull = o.full;
                    haveSps = true;
                } else if (o.type == bitstream::OBU_FRAME) {
                    frameObus.push_back(o);
                } else {
                    fail("unexpected OBU type");
                }
            } catch (const ParseFail& e) {
                FAIL("parse: " << e.msg);
            }
        }
        REQUIRE(haveSps);
        REQUIRE(!frameObus.empty());
        // The committed SPS OBU re-emitted through the generic writer.
        std::vector<std::uint8_t> spsOut(256, 0);
        std::uint32_t spsSize = 0;
        try {
            spsSize = bitstream::writeSequenceHeaderObu(spsOut.data(), sc);
        } catch (...) {
            FAIL("SPS emission threw");
        }
        REQUIRE(spsSize == spsFull.size());
        for (std::size_t i = 0; i < spsFull.size(); ++i) {
            if (spsOut[i] != spsFull[i]) {
                FAIL("SPS byte " << i << " mismatch: got 0x" << std::hex << (int)spsOut[i]
                                 << " want 0x" << (int)spsFull[i]);
            }
        }
        // Per-frame headers + tiles.
        std::vector<bitstream::FrameConfig> frames;
        std::vector<std::vector<std::uint8_t>> tiles;
        for (std::size_t fi = 0; fi < frameObus.size(); ++fi) {
            ParsedFrame pf;
            try {
                pf = parseFrameHeader(frameObus[fi].payload, &sc);
            } catch (const ParseFail& e) {
                FAIL("frame " << fi << " header parse: " << e.msg);
            }
            // frame header re-emitted through the generic writer
            std::vector<std::uint8_t> hdrOut(256, 0);
            const std::uint32_t hdrSize = bitstream::writeFrameHeaderObu(hdrOut.data(), sc, pf.fc);
            if (hdrSize != pf.headerBytes.size()) {
                FAIL("frame " << fi << " header size: got " << hdrSize << " want "
                              << pf.headerBytes.size());
            }
            for (std::size_t i = 0; i < pf.headerBytes.size(); ++i) {
                if (hdrOut[i] != pf.headerBytes[i]) {
                    FAIL("frame " << fi << " header byte " << i << " mismatch: got 0x" << std::hex
                                  << (int)hdrOut[i] << " want 0x" << (int)pf.headerBytes[i]);
                }
            }
            frames.push_back(pf.fc);
            tiles.push_back(pf.tile);
        }
        // Full stream re-assembly through assembleStream: TD + SPS + OBU_FRAMEs.
        std::vector<std::uint8_t> rebuilt(orig.size() + 512, 0);
        std::vector<const std::uint8_t*> tilePtrs;
        std::vector<std::uint32_t> tileSizes;
        for (std::size_t i = 0; i < tiles.size(); ++i) {
            tilePtrs.push_back(tiles[i].data());
            tileSizes.push_back((std::uint32_t)tiles[i].size());
        }
        const std::uint32_t rebuiltSize =
            bitstream::assembleStream(rebuilt.data(), sc, frames.data(), tilePtrs.data(),
                                      tileSizes.data(), (int)frames.size());
        REQUIRE(rebuiltSize == orig.size());
        for (std::size_t i = 0; i < orig.size(); ++i) {
            if (rebuilt[i] != orig[i]) {
                FAIL("stream byte " << i << " mismatch: got 0x" << std::hex << (int)rebuilt[i]
                                    << " want 0x" << (int)orig[i]);
            }
        }
        ++artifactCount;
    }
    CHECK(artifactCount == 21);
}

// ---------------------------------------------------------------------------
// New cells: generic writer vs the independent svtd_p4 walk
// (tools/golden_gen/expected_p4hdr.txt).
// ---------------------------------------------------------------------------
TEST_CASE("P4-1: generic writer matches the independent svtd_p4 walk on the new cells") {
    std::ifstream in(REPO_ROOT "/tools/golden_gen/expected_p4hdr.txt");
    REQUIRE(in.good());
    std::map<std::string, std::vector<std::uint8_t>> golden;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string id;
        std::size_t n = 0;
        ss >> id >> n;
        std::vector<std::uint8_t> bytes;
        std::string tok;
        while (ss >> tok) bytes.push_back((std::uint8_t)std::strtoul(tok.c_str(), nullptr, 16));
        REQUIRE(bytes.size() == n);
        golden[id] = std::move(bytes);
    }
    const std::vector<NewCell> cells = newCells();
    REQUIRE(golden.size() == cells.size());
    REQUIRE(cells.size() == 13);
    for (const NewCell& c : cells) {
        CAPTURE(c.id);
        auto it = golden.find(c.id);
        REQUIRE(it != golden.end());
        const std::vector<std::uint8_t>& want = it->second;
        REQUIRE(c.frames.size() == c.tiles.size());
        std::vector<const std::uint8_t*> tilePtrs;
        std::vector<std::uint32_t> tileSizes;
        for (const auto& t : c.tiles) {
            tilePtrs.push_back(t.data());
            tileSizes.push_back((std::uint32_t)t.size());
        }
        std::vector<std::uint8_t> out(want.size() + 512, 0);
        const std::uint32_t n =
            bitstream::assembleStream(out.data(), c.sc, c.frames.data(), tilePtrs.data(),
                                      tileSizes.data(), (int)c.frames.size());
        if (n != want.size()) {
            std::vector<std::uint8_t> hb(64, 0);
            const std::uint32_t hs = bitstream::writeFrameHeaderObu(hb.data(), c.sc, c.frames[0]);
            std::ostringstream hh;
            for (std::uint32_t i = 0; i < hs; ++i) hh << std::hex << (int)hb[i] << " ";
            FAIL("assembled size " << n << " != golden " << want.size() << " hdrSize=" << hs
                                   << " hdr=" << hh.str());
        }
        bool same = true;
        for (std::size_t i = 0; i < want.size(); ++i) {
            if (out[i] != want[i]) same = false;
        }
        if (!same) {
            std::ostringstream got, exp;
            for (std::size_t i = 0; i < want.size(); ++i) {
                got << std::hex << (int)out[i] << " ";
                exp << std::hex << (int)want[i] << " ";
            }
            FAIL("stream mismatch\n  got: " << got.str() << "\n  want: " << exp.str());
        }
        // The SPS alone (bytes [2, 2+spsLen)) must also match the golden's
        // SPS OBU; the frame header bytes are the OBU payload prefix. The
        // full-stream identity above already pins both, so this just
        // double-checks the SPS extent is the same as the generic writer's.
        std::vector<std::uint8_t> sps(64, 0);
        const std::uint32_t spsSize = bitstream::writeSequenceHeaderObu(sps.data(), c.sc);
        REQUIRE(spsSize > 0);
        for (std::uint32_t i = 0; i < spsSize; ++i) {
            if (out[2 + i] != sps[i]) FAIL("SPS extent differs at byte " << i);
        }
    }
}

// ---------------------------------------------------------------------------
// Refusals: the generic writers return 0 rather than emit a malformed stream.
// ---------------------------------------------------------------------------
TEST_CASE("P4-1: generic writers refuse unsupported configs loudly") {
    std::uint8_t buf[512];
    std::memset(buf, 0, sizeof(buf));
    {
        bitstream::StreamConfig bad{};
        bad.encoderBitDepth = 10;
        // P4-10: 10-bit MAIN 4:2:0 headers are writable.
        CHECK(bitstream::writeSequenceHeaderObu(buf, bad) > 0);
        bitstream::FrameConfig fc{};
        CHECK(bitstream::writeFrameHeaderObu(buf, bad, fc) > 0);
        CHECK(bitstream::assembleFrameObu(buf, bad, fc, nullptr, 0) > 0);
    }
    {
        // 12-bit MAIN is not an AV1 profile cell and remains refused.
        bitstream::StreamConfig bad{};
        bad.encoderBitDepth = 12;
        CHECK(bitstream::writeSequenceHeaderObu(buf, bad) == 0);
        bitstream::FrameConfig fc{};
        CHECK(bitstream::writeFrameHeaderObu(buf, bad, fc) == 0);
        CHECK(bitstream::assembleFrameObu(buf, bad, fc, nullptr, 0) == 0);
    }
    {
        bitstream::StreamConfig sc{};
        bitstream::FrameConfig fc{};
        // NULL tile with nonzero size is refused; NULL tile with zero size is a
        // legal empty tile for the header-only paths.
        CHECK(bitstream::assembleFrameObu(buf, sc, fc, nullptr, 4) == 0);
        CHECK(bitstream::assembleFrameObu(buf, sc, fc, nullptr, 0) > 0);
        // still_picture=1 cannot carry a multi-frame stream.
        bitstream::FrameConfig two[2];
        const std::uint8_t t[1] = {0};
        const std::uint8_t* tp[2] = {t, t};
        const std::uint32_t ts[2] = {1, 1};
        CHECK(bitstream::assembleStream(buf, sc, two, tp, ts, 2) == 0);
        CHECK(bitstream::assembleStream(buf, sc, two, tp, ts, 0) == 0);
        // a keyframe cannot carry inter-only syntax: refresh mask etc. are
        // ignored for a keyframe, so a keyframe config is always accepted.
        CHECK(bitstream::assembleStream(buf, sc, two, tp, ts, 1) > 0);
    }
}

// ---------------------------------------------------------------------------
// P4-6 F0: the 4-frame multi-frame SPS + keyframe header independent-walk rows
// (expected_p4rps.txt sps/fhdr rows; tools/golden_gen/main_p4rps.c reuses the
// P4-1 svtd_p4 independent walk on the F0 StreamConfig: 64x64 4:2:0 q100 30fps
// still_picture=0). The RPS-projected keyframe state refreshes all 8 slots
// (refresh_frame_mask 0xFF) with primary_ref_frame = PRIMARY_REF_NONE; the
// keyframe header itself does not write either field (spec 5.9.2 / reference
// entropy_coding.c:3394 primary-ref condition and :3399-3402 refresh-mask
// condition).
// ---------------------------------------------------------------------------
TEST_CASE("P4-6 F0: 4-frame multi-frame SPS + keyframe header bytes (independent walk)") {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4rps.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4rps.txt missing: " << path);
    std::vector<std::uint8_t> spsWant, fhdrWant;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string tag, nstr, h;
        if (!(ss >> tag >> nstr)) continue;
        if (tag == "sps" || tag == "fhdr") {
            std::vector<std::uint8_t>* dst = (tag == "sps") ? &spsWant : &fhdrWant;
            while (ss >> h) dst->push_back((std::uint8_t)std::strtoul(h.c_str(), nullptr, 16));
        }
    }
    REQUIRE(spsWant.size() == 11);
    REQUIRE(fhdrWant.size() == 6);
    bitstream::StreamConfig sc{};
    sc.width = 64;
    sc.height = 64;
    sc.maxWidth = 64;
    sc.maxHeight = 64;
    sc.stillPicture = 0;
    sc.frameRate = 30.0;
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = 100;
    frame.refreshFrameMask = 0xFF;  // RPS-projected keyframe state
    std::vector<std::uint8_t> sps(64, 0), hdr(64, 0);
    const std::uint32_t spsSize = bitstream::writeSequenceHeaderObu(sps.data(), sc);
    REQUIRE(spsSize == spsWant.size());
    for (size_t i = 0; i < spsWant.size(); ++i) CHECK((int)sps[i] == (int)spsWant[i]);
    const std::uint32_t hdrSize = bitstream::writeFrameHeaderObu(hdr.data(), sc, frame);
    REQUIRE(hdrSize == fhdrWant.size());
    for (size_t i = 0; i < fhdrWant.size(); ++i) CHECK((int)hdr[i] == (int)fhdrWant[i]);
}

// ---------------------------------------------------------------------------
// P4-6: per-frame temporal unit assembly (reference packetization_process.c:
// one TU per frame: TD + [SPS when frame_type == KEY_FRAME] + OBU_FRAME;
// packetization_process.c:779-785 writes the SPS for every KEY_FRAME). The
// oracle composes the expected bytes from the independent P4-6 rows in
// expected_p4rps.txt (TD 12 00, SPS, OBU_FRAME header 32 + uleb(6 + tile),
// the 6-byte keyframe header, the tile bytes).
// ---------------------------------------------------------------------------
TEST_CASE("P4-6: assembleFrameTu per-frame TU = TD + SPS + OBU_FRAME (independent composition)") {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4rps.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4rps.txt missing: " << path);
    std::vector<std::uint8_t> spsWant, fhdrWant;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string tag, nstr, h;
        if (!(ss >> tag >> nstr)) continue;
        std::vector<std::uint8_t>* dst = (tag == "sps") ? &spsWant : (tag == "fhdr") ? &fhdrWant : nullptr;
        if (dst == nullptr) continue;
        while (ss >> h) dst->push_back((std::uint8_t)std::strtoul(h.c_str(), nullptr, 16));
    }
    REQUIRE(spsWant.size() == 11);
    REQUIRE(fhdrWant.size() == 6);
    bitstream::StreamConfig sc{};
    sc.width = 64;
    sc.height = 64;
    sc.maxWidth = 64;
    sc.maxHeight = 64;
    sc.stillPicture = 0;
    sc.frameRate = 30.0;
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = 100;
    frame.refreshFrameMask = 0xFF;
    const std::uint8_t tile[2] = {0xde, 0xad};
    std::vector<std::uint8_t> want;
    want.push_back(0x12);
    want.push_back(0x00);
    want.insert(want.end(), spsWant.begin(), spsWant.end());
    want.push_back(0x32);  // OBU_FRAME, has_size=1
    want.push_back((std::uint8_t)(6 + (int)sizeof(tile)));  // uleb of 8
    want.insert(want.end(), fhdrWant.begin(), fhdrWant.end());
    want.push_back(tile[0]);
    want.push_back(tile[1]);
    std::vector<std::uint8_t> got(64, 0);
    const std::uint32_t n = bitstream::assembleFrameTu(got.data(), sc, frame, tile, 2);
    REQUIRE(n == want.size());
    for (size_t i = 0; i < want.size(); ++i) CHECK((int)got[i] == (int)want[i]);
}

// ---------------------------------------------------------------------------
// P4-6 F1: the low-delay P headers (expected_p4rps_f1.txt): the independent
// generic keyframe walk with refresh_frame_context BACKWARD (khdr) and the
// 88-bit inter header walk (ihdr 1..3) against the generic FrameConfig writer.
// Cross-checks against committed artifacts: khdr_f0 == the F0 artifact's
// frame-0 keyframe header; ihdr_a == artifact A's inter header (extracted from
// structural_inter_search64.obu, 30 e0 20 00 00 43 64 00 00 02 80).
// ---------------------------------------------------------------------------
TEST_CASE("P4-6 F1: low-delay P headers - independent walk, F0/A artifact cross-checks") {
    const std::string path = std::string(REPO_ROOT) + "/tools/golden_gen/expected_p4rps_f1.txt";
    std::ifstream f(path, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "expected_p4rps_f1.txt missing: " << path);
    std::vector<std::uint8_t> spsWant, khdrF0Want, khdrWant, ihdrAWant;
    std::vector<std::uint8_t> ihdrWant[4];
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string tag, a, b, h;
        if (!(ss >> tag)) continue;
        if (tag == "sps" || tag == "khdr_f0" || tag == "khdr" || tag == "ihdr_a" || tag == "ihdr") {
            if (tag == "ihdr") {
                ss >> a >> b;  // frame index + byte count
            } else {
                ss >> b;
            }
            std::vector<std::uint8_t>* dst = nullptr;
            if (tag == "sps") dst = &spsWant;
            else if (tag == "khdr_f0") dst = &khdrF0Want;
            else if (tag == "khdr") dst = &khdrWant;
            else if (tag == "ihdr_a") dst = &ihdrAWant;
            else dst = &ihdrWant[(int)std::strtol(a.c_str(), nullptr, 10)];
            while (ss >> h) dst->push_back((std::uint8_t)std::strtoul(h.c_str(), nullptr, 16));
        }
    }
    REQUIRE(spsWant.size() == 11);
    REQUIRE(khdrF0Want.size() == 6);
    REQUIRE(khdrWant.size() == 6);
    REQUIRE(ihdrAWant.size() == 11);
    for (int i = 1; i <= 3; ++i) REQUIRE(ihdrWant[i].size() == 11);

    bitstream::StreamConfig sc{};
    sc.width = 64;
    sc.height = 64;
    sc.maxWidth = 64;
    sc.maxHeight = 64;
    sc.stillPicture = 0;
    sc.frameRate = 30.0;

    // SPS row == the F0 multi-frame SPS in the generic writer.
    {
        std::vector<std::uint8_t> sps(64, 0);
        const std::uint32_t n = bitstream::writeSequenceHeaderObu(sps.data(), sc);
        REQUIRE(n == spsWant.size());
        for (std::size_t i = 0; i < spsWant.size(); ++i) CHECK((int)sps[i] == (int)spsWant[i]);
    }

    // Keyframe header rows: khdr_f0 (DISABLED bit 1) and khdr (BACKWARD bit 0).
    {
        bitstream::FrameConfig kf{};
        kf.frameType = 0;
        kf.baseQIdx = 100;
        kf.refreshFrameContextBackward = 0;
        std::vector<std::uint8_t> hdr(32, 0);
        std::uint32_t n = bitstream::writeFrameHeaderObu(hdr.data(), sc, kf);
        REQUIRE(n == khdrF0Want.size());
        for (std::size_t i = 0; i < khdrF0Want.size(); ++i)
            CHECK((int)hdr[i] == (int)khdrF0Want[i]);
        kf.refreshFrameContextBackward = 1;
        std::fill(hdr.begin(), hdr.end(), 0);
        n = bitstream::writeFrameHeaderObu(hdr.data(), sc, kf);
        REQUIRE(n == khdrWant.size());
        for (std::size_t i = 0; i < khdrWant.size(); ++i)
            CHECK((int)hdr[i] == (int)khdrWant[i]);
    }

    // Artifact cross-checks: the F0 artifact's frame-0 keyframe header and
    // artifact A's inter header (parsed from the committed TUs).
    {
        std::ifstream f0(std::string(REPO_ROOT) +
                             "/src/l8_bitstream/tests/goldens/structural_f0_4frame.obu",
                         std::ios::binary);
        REQUIRE(f0.good());
        std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(f0)),
                                    std::istreambuf_iterator<char>());
        // TD(2) + SPS(11) + OBU_FRAME header(0x32) + uleb(1) + keyframe header(6).
        REQUIRE(b.size() > 21);
        CHECK((int)b[0] == 0x12);
        CHECK((int)b[1] == 0x00);
        for (std::size_t i = 0; i < spsWant.size(); ++i) CHECK((int)b[2 + i] == (int)spsWant[i]);
        CHECK((int)b[13] == 0x32);
        // The F0 frame-0 header bytes sit after the uleb length; parse it.
        std::size_t pos = 14;
        std::uint32_t payload = 0;
        int shift = 0;
        while (true) {
            const int c = (int)b[pos++];
            payload |= (std::uint32_t)(c & 0x7f) << shift;
            if ((c & 0x80) == 0) break;
            shift += 7;
        }
        CHECK(payload == 149);  // 6-byte keyframe header + 143-byte tile
        for (std::size_t i = 0; i < khdrF0Want.size(); ++i)
            CHECK((int)b[pos + i] == (int)khdrF0Want[i]);
        // And khdr differs from khdr_f0 only in the refresh_frame_context bit.
        CHECK((int)khdrWant[1] != (int)khdrF0Want[1]);
    }
    {
        std::ifstream fa(std::string(REPO_ROOT) +
                             "/src/l8_bitstream/tests/goldens/structural_inter_search64.obu",
                         std::ios::binary);
        REQUIRE(fa.good());
        std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(fa)),
                                    std::istreambuf_iterator<char>());
        std::size_t pos = 2;  // skip TD
        const auto readUleb = [&](std::size_t p, std::uint32_t* v) {
            std::uint32_t x = 0;
            int sh = 0;
            while (true) {
                const int c = (int)b[p++];
                x |= (std::uint32_t)(c & 0x7f) << sh;
                if ((c & 0x80) == 0) break;
                sh += 7;
            }
            *v = x;
            return p;
        };
        REQUIRE((int)b[pos] == 0x0a);
        pos++;
        std::uint32_t n = 0;
        pos = readUleb(pos, &n);
        pos += n;  // SPS payload
        REQUIRE((int)b[pos] == 0x32);
        pos++;
        pos = readUleb(pos, &n);
        pos += n;  // frame 0 payload
        REQUIRE((int)b[pos] == 0x12);
        REQUIRE((int)b[pos + 1] == 0x00);
        pos += 2;
        REQUIRE((int)b[pos] == 0x32);
        pos++;
        pos = readUleb(pos, &n);
        REQUIRE(n >= 11);
        for (std::size_t i = 0; i < ihdrAWant.size(); ++i)
            CHECK((int)b[pos + i] == (int)ihdrAWant[i]);
    }

    // ihdr_a through the generic writer: artifact-A config (primary_ref 7,
    // refresh 0x01, backward 0, allow_hp 1, tx_mode_select 1).
    {
        bitstream::FrameConfig a{};
        a.frameType = 1;
        a.baseQIdx = 100;
        a.refreshFrameMask = 0x01;
        a.refDpbIndex[0] = a.refDpbIndex[1] = a.refDpbIndex[2] = 0;
        a.refDpbIndex[3] = a.refDpbIndex[4] = a.refDpbIndex[5] = a.refDpbIndex[6] = 0;
        a.referenceMode = 0;
        a.allowHighPrecisionMv = 1;
        a.txModeSelect = 1;
        a.primaryRefFrame = 7;
        a.refreshFrameContextBackward = 0;
        std::vector<std::uint8_t> hdr(32, 0);
        const std::uint32_t n = bitstream::writeFrameHeaderObu(hdr.data(), sc, a);
        REQUIRE(n == ihdrAWant.size());
        for (std::size_t i = 0; i < ihdrAWant.size(); ++i)
            CHECK((int)hdr[i] == (int)ihdrAWant[i]);
    }

    // ihdr 1..3 through the generic writer: F1 P-frame configs.
    const int masks[4] = {0, 0x02, 0x04, 0x01};
    const int lasts[4] = {0, 0, 1, 2};
    for (int fi = 1; fi <= 3; ++fi) {
        CAPTURE(fi);
        bitstream::FrameConfig p{};
        p.frameType = 1;
        p.baseQIdx = 100;
        p.refreshFrameMask = masks[fi];
        for (int i = 0; i < 7; ++i) p.refDpbIndex[i] = lasts[fi];
        p.referenceMode = 0;
        p.allowHighPrecisionMv = 1;
        p.txModeSelect = 1;
        p.primaryRefFrame = 0;
        p.refreshFrameContextBackward = 1;
        std::vector<std::uint8_t> hdr(32, 0);
        const std::uint32_t n = bitstream::writeFrameHeaderObu(hdr.data(), sc, p);
        REQUIRE(n == ihdrWant[fi].size());
        for (std::size_t i = 0; i < ihdrWant[fi].size(); ++i)
            CHECK((int)hdr[i] == (int)ihdrWant[fi][i]);
    }
}
