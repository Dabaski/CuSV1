// P4-8: the Av1GpuEnc C ABI session over the existing keyframe walk.
//
// The session is the first real consumer of the library boundary
// (docs/ffmpeg_integration.md "Prerequisite: the encoder-core C contract").
// P4-8 wires the single-frame keyframe path only:
//   64x64 4:2:0 q100 (or any qindex 1..255): pipeline::encodeFrameChromaQ
//     (the CS4 chroma walk, lumaB = 64) -> tile -> bitstream::assembleStream
//     (generic P4-1 writer: TD + SPS(still_picture=1) + OBU_FRAME);
//   64x64 monochrome: pipeline::encodeFrameAuto64x64Q (the FS5b mono walk)
//     -> tile -> bitstream::assembleStream with the D1 mono color section.
// The 64x64 walk is the only geometry the landed keyframe drivers carry;
// other geometries need the generic recursive walk (P4-3), multi-frame the
// session loop / slot table (P4-6), lossless P4-9 and 10-bit P4-10.
#include "cusv1/av1_gpu_enc.h"

#include <cstring>
#include <new>
#include <string>
#include <vector>

// Include order matters: l7's inter_symbols.h (via stream_writer.h ->
// header_symbols.h) must precede pipeline.h, which pulls l16_rdo/rate_est.h
// and its SWITCHABLE_FILTERS macro (see inter_rate_bridge.h:13-16).
#include "bitstream.h"
#include "stream_writer.h"
#include "pipeline.h"

namespace {

constexpr int kKeyWidth = 64;
constexpr int kKeyHeight = 64;

std::string& createError() {
    static std::string err;
    return err;
}

}  // namespace

struct Av1GpuEnc {
    Av1GpuCfg cfg{};
    bool haveFrame = false;
    bool delivered = false;
    int64_t pts = 0;
    std::string lastError;
    std::vector<std::uint8_t> packet;
    std::vector<std::uint8_t> reconY;
    std::vector<std::uint8_t> reconU;
    std::vector<std::uint8_t> reconV;
};

namespace {

void setError(Av1GpuEnc* enc, const std::string& msg) {
    if (enc != nullptr) enc->lastError = msg;
}

bool isPinned64(int w, int h) { return w == kKeyWidth && h == kKeyHeight; }

// P4-3 supported geometry surface for the generic all-NONE keyframe walk:
// W/H multiples of 8, max(W,H) <= 256 (the DcSignLevelCoeffNa above/left
// arrays hold 64 mi units), and every 64x64 SB root has BOTH halves in frame:
// has_rows = (mi_row + 8 < mi_rows) AND has_cols = (mi_col + 8 < mi_cols).
// A partial edge SB whose remaining extent is >= 32 px (e.g. 176 wide: last
// SB has 48 px) still has both flags true and codes a full 64x64 leaf (the
// prediction/coeff contexts clamp to the visible extent). A partial edge with
// < 32 px remaining (e.g. 176x144: bottom SB row has 16 px; 1280x720: 16 px)
// has has_rows/has_cols false and forces a partition split (the reference
// only signal 2-symbol aliases there), which is the recursive-partition /
// 16x16-leaf follow-up - refused explicitly.
bool genericGeometrySupported(int w, int h, std::string* reason) {
    if (w % 8 != 0 || h % 8 != 0) {
        *reason = "keyframe geometry must be multiples of 8 (got " + std::to_string(w) + "x" +
                  std::to_string(h) + ")";
        return false;
    }
    if (w > 256 || h > 256) {
        *reason = "keyframe geometry max dim is 256 for the all-NONE walk (DcSignLevelCoeffNa "
                  "above/left hold 64 mi units; larger frames need the grown arrays)";
        return false;
    }
    const int miRows = 2 * ((h + 7) >> 3);
    const int miCols = 2 * ((w + 7) >> 3);
    const int sbCols = (w + 63) / 64;
    const int sbRows = (h + 63) / 64;
    for (int r = 0; r < sbRows; ++r) {
        for (int c = 0; c < sbCols; ++c) {
            if (!((16 * r + 8 < miRows) && (16 * c + 8 < miCols))) {
                *reason = "all-NONE 64x64 SB root needs both halves in frame (has_rows && "
                          "has_cols): a partial edge SB with < 32 px remaining (e.g. 176x144 "
                          "bottom row) forces a split; the recursive partition tree / 16x16 "
                          "leaves are the P4-3 follow-up";
                return false;
            }
        }
    }
    return true;
}

std::uint32_t runKeyframe420(Av1GpuEnc* enc, const std::uint8_t* y, const std::uint8_t* u,
                             const std::uint8_t* v, int ys, int us, int vs) {
    pixels::Plane srcY(kKeyWidth, kKeyHeight, 8), srcU(kKeyWidth / 2, kKeyHeight / 2, 8),
        srcV(kKeyWidth / 2, kKeyHeight / 2, 8);
    pixels::Plane recY(kKeyWidth, kKeyHeight, 8), recU(kKeyWidth / 2, kKeyHeight / 2, 8),
        recV(kKeyWidth / 2, kKeyHeight / 2, 8);
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            srcY.at(col, row) = y[row * ys + col];
    for (int row = 0; row < kKeyHeight / 2; ++row)
        for (int col = 0; col < kKeyWidth / 2; ++col) {
            srcU.at(col, row) = u[row * us + col];
            srcV.at(col, row) = v[row * vs + col];
        }
    std::vector<std::int32_t> coeffsY(4096, 0), coeffsU(1024, 0), coeffsV(1024, 0);
    std::uint8_t modesY[1] = {0}, modesU[1] = {0}, modesV[1] = {0};
    std::uint16_t eobsY[1] = {0}, eobsU[1] = {0}, eobsV[1] = {0};
    std::vector<std::uint8_t> tile(1 << 16, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNa naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = tile.data();
    pipeline::encodeFrameChromaQ(srcY, srcU, srcV, recY, recU, recV, coeffsY.data(),
                                 coeffsU.data(), coeffsV.data(), modesY, modesU, modesV, eobsY,
                                 eobsU, eobsV, enc->cfg.qp, 64, &w, &fc, &naY, &naU, &naV);
    if (w.pos == 0 || w.pos > tile.size()) return 0;
    bitstream::StreamConfig sc{};
    sc.width = kKeyWidth;
    sc.height = kKeyHeight;
    sc.maxWidth = enc->cfg.max_width > 0 ? enc->cfg.max_width : kKeyWidth;
    sc.maxHeight = enc->cfg.max_height > 0 ? enc->cfg.max_height : kKeyHeight;
    sc.stillPicture = 1;
    sc.monochrome = 0;
    sc.frameRate = (double)enc->cfg.fps_num / (double)enc->cfg.fps_den;
    sc.level = enc->cfg.level;
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = enc->cfg.qp;
    std::vector<std::uint8_t> out((1 << 16) + 512, 0);
    const std::uint8_t* tilePtr = tile.data();
    const std::uint32_t tileSize = (std::uint32_t)w.pos;
    const std::uint32_t n = bitstream::assembleStream(out.data(), sc, &frame, &tilePtr, &tileSize, 1);
    if (n == 0) return 0;
    out.resize(n);
    enc->packet = std::move(out);
    enc->reconY.resize((std::size_t)kKeyWidth * kKeyHeight);
    enc->reconU.resize((std::size_t)(kKeyWidth / 2) * (kKeyHeight / 2));
    enc->reconV.resize((std::size_t)(kKeyWidth / 2) * (kKeyHeight / 2));
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            enc->reconY[(std::size_t)row * kKeyWidth + col] = recY.at(col, row);
    for (int row = 0; row < kKeyHeight / 2; ++row)
        for (int col = 0; col < kKeyWidth / 2; ++col) {
            enc->reconU[(std::size_t)row * (kKeyWidth / 2) + col] = recU.at(col, row);
            enc->reconV[(std::size_t)row * (kKeyWidth / 2) + col] = recV.at(col, row);
        }
    return (std::uint32_t)enc->packet.size();
}

std::uint32_t runKeyframeMono(Av1GpuEnc* enc, const std::uint8_t* y, int ys) {
    pixels::Plane srcY(kKeyWidth, kKeyHeight, 8), recY(kKeyWidth, kKeyHeight, 8);
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            srcY.at(col, row) = y[row * ys + col];
    std::vector<std::int32_t> coeffs(4096, 0);
    std::uint8_t modes[1] = {0};
    std::vector<std::uint8_t> tile(1 << 16, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNa na;
    std::memset(&na, 0xFF, sizeof(na));
    w.ec.buf = tile.data();
    pipeline::encodeFrameAuto64x64Q(srcY, recY, coeffs.data(), modes, enc->cfg.qp, &w, &fc, &na);
    if (w.pos == 0 || w.pos > tile.size()) return 0;
    bitstream::StreamConfig sc{};
    sc.width = kKeyWidth;
    sc.height = kKeyHeight;
    sc.maxWidth = enc->cfg.max_width > 0 ? enc->cfg.max_width : kKeyWidth;
    sc.maxHeight = enc->cfg.max_height > 0 ? enc->cfg.max_height : kKeyHeight;
    sc.stillPicture = 1;
    sc.monochrome = 1;
    sc.frameRate = (double)enc->cfg.fps_num / (double)enc->cfg.fps_den;
    sc.level = enc->cfg.level;
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = enc->cfg.qp;
    std::vector<std::uint8_t> out((1 << 16) + 512, 0);
    const std::uint8_t* tilePtr = tile.data();
    const std::uint32_t tileSize = (std::uint32_t)w.pos;
    const std::uint32_t n = bitstream::assembleStream(out.data(), sc, &frame, &tilePtr, &tileSize, 1);
    if (n == 0) return 0;
    out.resize(n);
    enc->packet = std::move(out);
    enc->reconY.resize((std::size_t)kKeyWidth * kKeyHeight);
    for (int row = 0; row < kKeyHeight; ++row)
        for (int col = 0; col < kKeyWidth; ++col)
            enc->reconY[(std::size_t)row * kKeyWidth + col] = recY.at(col, row);
    return (std::uint32_t)enc->packet.size();
}

// P4-3: the generic keyframe SB-grid walk behind the same session (all
// geometries other than the pinned 64x64 decision walk; 4:2:0 or mono).
std::uint32_t runKeyframeGrid(Av1GpuEnc* enc, const std::uint8_t* y, const std::uint8_t* u,
                              const std::uint8_t* v, int ys, int us, int vs, int monochrome) {
    const int W = enc->cfg.width, H = enc->cfg.height;
    const int cw = W / 2, ch = H / 2;
    const int sbCols = (W + 63) / 64, sbRows = (H + 63) / 64;
    const int sbCount = sbCols * sbRows;
    pixels::Plane srcY(W, H, 8), recY(W, H, 8);
    pixels::Plane srcU(cw, ch, 8), srcV(cw, ch, 8), recU(cw, ch, 8), recV(cw, ch, 8);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col) srcY.at(col, row) = y[row * ys + col];
    if (!monochrome) {
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                srcU.at(col, row) = u[row * us + col];
                srcV.at(col, row) = v[row * vs + col];
            }
    }
    std::vector<std::int32_t> coeffsY((std::size_t)sbCount * 1024, 0);
    std::vector<std::int32_t> coeffsU((std::size_t)sbCount * 1024, 0);
    std::vector<std::int32_t> coeffsV((std::size_t)sbCount * 1024, 0);
    std::vector<std::uint16_t> eobsY(sbCount, 0), eobsU(sbCount, 0), eobsV(sbCount, 0);
    // Generous tile buffer (the walk is residual-coded at qindex; W*H*8 + 64K
    // covers the worst measured cell by a wide margin; odEcStopEncode + w.pos
    // bounds the real size).
    std::vector<std::uint8_t> tile((std::size_t)W * H * 8 + 65536, 0);
    entropy::AomWriter w{};
    entropy::EcFrameContext fc{};
    entropy::DcSignLevelCoeffNa naY, naU, naV;
    std::memset(&naY, 0xFF, sizeof(naY));
    std::memset(&naU, 0xFF, sizeof(naU));
    std::memset(&naV, 0xFF, sizeof(naV));
    w.ec.buf = tile.data();
    pipeline::encodeFrameKeyframeGridQ(srcY, srcU, srcV, recY, recU, recV, coeffsY.data(),
                                       coeffsU.data(), coeffsV.data(), eobsY.data(), eobsU.data(),
                                       eobsV.data(), enc->cfg.qp, &w, &fc, &naY, &naU, &naV,
                                       monochrome);
    if (w.pos == 0 || w.pos > tile.size()) return 0;
    bitstream::StreamConfig sc{};
    sc.width = W;
    sc.height = H;
    sc.maxWidth = enc->cfg.max_width > 0 ? enc->cfg.max_width : W;
    sc.maxHeight = enc->cfg.max_height > 0 ? enc->cfg.max_height : H;
    sc.stillPicture = 1;
    sc.monochrome = monochrome ? 1 : 0;
    sc.frameRate = (double)enc->cfg.fps_num / (double)enc->cfg.fps_den;
    sc.level = enc->cfg.level;
    bitstream::FrameConfig frame{};
    frame.frameType = 0;
    frame.baseQIdx = enc->cfg.qp;
    std::vector<std::uint8_t> out(tile.size() + 4096, 0);
    const std::uint8_t* tilePtr = tile.data();
    const std::uint32_t tileSize = (std::uint32_t)w.pos;
    const std::uint32_t n = bitstream::assembleStream(out.data(), sc, &frame, &tilePtr, &tileSize, 1);
    if (n == 0) return 0;
    out.resize(n);
    enc->packet = std::move(out);
    enc->reconY.resize((std::size_t)W * H);
    for (int row = 0; row < H; ++row)
        for (int col = 0; col < W; ++col)
            enc->reconY[(std::size_t)row * W + col] = recY.at(col, row);
    if (!monochrome) {
        enc->reconU.resize((std::size_t)cw * ch);
        enc->reconV.resize((std::size_t)cw * ch);
        for (int row = 0; row < ch; ++row)
            for (int col = 0; col < cw; ++col) {
                enc->reconU[(std::size_t)row * cw + col] = recU.at(col, row);
                enc->reconV[(std::size_t)row * cw + col] = recV.at(col, row);
            }
    }
    return (std::uint32_t)enc->packet.size();
}

}  // namespace

extern "C" {

const char* av1_gpu_enc_version(void) { return CUSV1_VERSION_STRING; }

const char* av1_gpu_enc_last_create_error(void) { return createError().c_str(); }

const char* av1_gpu_enc_last_error(const Av1GpuEnc* enc) {
    if (enc == nullptr) return createError().c_str();
    return enc->lastError.c_str();
}

Av1GpuEnc* av1_gpu_enc_create(const Av1GpuCfg* cfg) {
    createError().clear();
    if (cfg == nullptr) {
        createError() = "cfg is NULL";
        return nullptr;
    }
    // P4-3: the pinned 64x64 decision walk stays behind the 64x64 config; other
    // geometries route through the generic all-NONE SB-grid walk
    // (genericGeometrySupported). 64x64 is always accepted (the pinned path).
    if (!isPinned64(cfg->width, cfg->height)) {
        std::string why;
        if (!genericGeometrySupported(cfg->width, cfg->height, &why)) {
            createError() = why;
            return nullptr;
        }
    }
    if (cfg->bit_depth != 8) {
        createError() = "P4-8 supports 8-bit only (10/12-bit is P4-10)";
        return nullptr;
    }
    if (cfg->chroma != AV1_GPU_CHROMA_420 && cfg->chroma != AV1_GPU_CHROMA_MONO) {
        createError() = "chroma must be AV1_GPU_CHROMA_420 or AV1_GPU_CHROMA_MONO";
        return nullptr;
    }
    if (cfg->qp == 0) {
        createError() = "qp 0 (lossless) is not wired yet (P4-9)";
        return nullptr;
    }
    if (cfg->qp < 0 || cfg->qp > 255) {
        createError() = "qp (base_q_idx) must be 1..255";
        return nullptr;
    }
    if (cfg->bitrate != 0 || cfg->crf != 0) {
        createError() = "bitrate/crf rate control is not wired yet (P4-12)";
        return nullptr;
    }
    if (cfg->preset != 0) {
        createError() = "preset is reserved (the mode_config conveyor is P4-6)";
        return nullptr;
    }
    if (cfg->gop_size != 0 && cfg->gop_size != 1) {
        createError() = "gop_size > 1 needs the multi-frame session (P4-6)";
        return nullptr;
    }
    // P4-2: level derivation surface. level 0 = derive; else static_config.level
    // encoding (major*10+minor). SPS max dims default to the frame dims and may
    // be larger (frame_size_override_flag = 1); the generic writer's single-tile
    // surface bounds them (<= 4096 and <= 2304 SBs of 64x64).
    if (cfg->level != 0) {
        const int major = cfg->level / 10;
        const int minor = cfg->level % 10;
        if (major < 2 || major > 6 || minor < 0 || minor > 3) {
            createError() = "level must be 0 (auto) or 20..63 with major 2..6 and minor 0..3";
            return nullptr;
        }
    }
    if (cfg->max_width < 0 || cfg->max_height < 0) {
        createError() = "max_width/max_height must be non-negative (0 = frame dims)";
        return nullptr;
    }
    if (cfg->max_width != 0 || cfg->max_height != 0) {
        const int mw = cfg->max_width > 0 ? cfg->max_width : cfg->width;
        const int mh = cfg->max_height > 0 ? cfg->max_height : cfg->height;
        if (mw < cfg->width || mh < cfg->height) {
            createError() = "max_width/max_height must be >= width/height";
            return nullptr;
        }
        if (mw > 4096 || mh > 4096) {
            createError() = "SPS max dims above 4096 need multi-tile (P4-4)";
            return nullptr;
        }
        const int sbCols = (mw + 63) / 64;
        const int sbRows = (mh + 63) / 64;
        if (sbCols * sbRows > 2304) {
            createError() = "SPS max dims exceed the single-tile area limit";
            return nullptr;
        }
    }
    Av1GpuEnc* enc = new (std::nothrow) Av1GpuEnc();
    if (enc == nullptr) {
        createError() = "out of memory";
        return nullptr;
    }
    enc->cfg = *cfg;
    if (enc->cfg.fps_num == 0) enc->cfg.fps_num = 30;
    if (enc->cfg.fps_den == 0) enc->cfg.fps_den = 1;
    if (enc->cfg.fps_num < 0 || enc->cfg.fps_den < 0) {
        createError() = "fps_num/fps_den must be non-negative";
        delete enc;
        return nullptr;
    }
    return enc;
}

int av1_gpu_enc_send_frame(Av1GpuEnc* enc, const void* y, const void* u, const void* v,
                           const int strides[3], int64_t pts) {
    if (enc == nullptr) return AV1_GPU_ENC_ERR_INVALID;
    if (enc->haveFrame) {
        setError(enc, "single-frame session: a frame was already sent");
        return AV1_GPU_ENC_ERR_STATE;
    }
    if (y == nullptr) {
        setError(enc, "y plane is NULL");
        return AV1_GPU_ENC_ERR_INVALID;
    }
    if (enc->cfg.chroma == AV1_GPU_CHROMA_MONO) {
        if (u != nullptr || v != nullptr) {
            setError(enc, "mono frame requires u == v == NULL");
            return AV1_GPU_ENC_ERR_INVALID;
        }
    } else if (u == nullptr || v == nullptr) {
        setError(enc, "4:2:0 frame requires u and v planes");
        return AV1_GPU_ENC_ERR_INVALID;
    }
    const int W = enc->cfg.width, H = enc->cfg.height;
    int ys = W, us = W / 2, vs = W / 2;
    if (strides != nullptr) {
        ys = strides[0];
        us = strides[1];
        vs = strides[2];
        if (ys < W) {
            setError(enc, "y stride must be >= width");
            return AV1_GPU_ENC_ERR_INVALID;
        }
        if (enc->cfg.chroma == AV1_GPU_CHROMA_420 && (us < W / 2 || vs < W / 2)) {
            setError(enc, "u/v stride must be >= width/2");
            return AV1_GPU_ENC_ERR_INVALID;
        }
    }
    const std::uint8_t* yp = static_cast<const std::uint8_t*>(y);
    std::uint32_t n = 0;
    const bool pinned = isPinned64(W, H);
    if (enc->cfg.chroma == AV1_GPU_CHROMA_MONO) {
        n = pinned ? runKeyframeMono(enc, yp, ys)
                   : runKeyframeGrid(enc, yp, nullptr, nullptr, ys, 0, 0, 1);
    } else {
        const std::uint8_t* up = static_cast<const std::uint8_t*>(u);
        const std::uint8_t* vp = static_cast<const std::uint8_t*>(v);
        n = pinned ? runKeyframe420(enc, yp, up, vp, ys, us, vs)
                   : runKeyframeGrid(enc, yp, up, vp, ys, us, vs, 0);
    }
    if (n == 0) {
        setError(enc, "keyframe walk/assembly failed");
        return AV1_GPU_ENC_ERR_UNSUPPORTED;
    }
    enc->haveFrame = true;
    enc->delivered = false;
    enc->pts = pts;
    enc->lastError.clear();
    return AV1_GPU_ENC_OK;
}

int av1_gpu_enc_receive_packet(Av1GpuEnc* enc, uint8_t** buf, size_t* size, int64_t* pts) {
    if (enc == nullptr || buf == nullptr || size == nullptr) return AV1_GPU_ENC_ERR_INVALID;
    if (!enc->haveFrame) return AV1_GPU_ENC_AGAIN;
    if (enc->delivered) return AV1_GPU_ENC_EOF;
    enc->delivered = true;
    *buf = enc->packet.data();
    *size = enc->packet.size();
    if (pts != nullptr) *pts = enc->pts;
    return AV1_GPU_ENC_OK;
}

int av1_gpu_enc_recon(Av1GpuEnc* enc, const uint8_t** y, const uint8_t** u, const uint8_t** v,
                      int* width, int* height) {
    if (enc == nullptr || y == nullptr || width == nullptr || height == nullptr)
        return AV1_GPU_ENC_ERR_INVALID;
    if (!enc->haveFrame) {
        setError(enc, "no frame has been encoded yet");
        return AV1_GPU_ENC_ERR_STATE;
    }
    *y = enc->reconY.data();
    if (enc->cfg.chroma == AV1_GPU_CHROMA_MONO) {
        if (u != nullptr) *u = nullptr;
        if (v != nullptr) *v = nullptr;
    } else {
        if (u != nullptr) *u = enc->reconU.data();
        if (v != nullptr) *v = enc->reconV.data();
    }
    *width = enc->cfg.width;
    *height = enc->cfg.height;
    return AV1_GPU_ENC_OK;
}

void av1_gpu_enc_destroy(Av1GpuEnc* enc) { delete enc; }

}  // extern "C"
