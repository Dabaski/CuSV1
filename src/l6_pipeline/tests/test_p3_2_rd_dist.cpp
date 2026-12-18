// P3-2: compiled-SVT replay for calc_scr_to_recon_dist_per_quadrant
// (product_coding_loop.c:7980-8033; 50 non-blank reference lines).
//
// Oracle: tools/golden_gen/expected_p3rd.txt, tag rd_quad, emitted by
// golden_p3rd (Section 5; svt_p3rd_gen.c carries the verbatim
// calc_scr_to_recon_dist_per_quadrant and svt_spatial_full_distortion_kernel_c
// extracts, p3rd_shims.h the windows). The test rebuilds the identical src /
// recon plane fixture and compares the four quadrant distances.
#include <doctest.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "rd_dist.h"

namespace {

struct Rows {
    std::map<std::string, std::vector<std::vector<long long>>> byTag;
    bool load(const std::string& path) {
        std::ifstream in(path);
        if (!in) return false;
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream ss(line);
            std::string tag;
            ss >> tag;
            std::vector<long long> v;
            long long x;
            while (ss >> x) v.push_back(x);
            byTag[tag].push_back(std::move(v));
        }
        return true;
    }
};

// The plane fixture of main_p3rd.c's init_quad_planes() / emit_rd_quad().
constexpr int kYDim = 96;
constexpr int kUDim = 48;
struct Planes {
    std::uint8_t srcY[kYDim * kYDim], recY[kYDim * kYDim];
    std::uint8_t srcU[kUDim * kUDim], recU[kUDim * kUDim];
    std::uint8_t srcV[kUDim * kUDim], recV[kUDim * kUDim];
    Planes() {
        for (int i = 0; i < kYDim * kYDim; ++i) {
            srcY[i] = (std::uint8_t)((i * 7 + (i / kYDim) * 13 + 3) & 0xFF);
            recY[i] = (std::uint8_t)((i * 5 + (i / kYDim) * 11 + 17) & 0xFF);
        }
        for (int i = 0; i < kUDim * kUDim; ++i) {
            srcU[i] = (std::uint8_t)((i * 3 + 5) & 0xFF);
            recU[i] = (std::uint8_t)((i * 9 + 29) & 0xFF);
            srcV[i] = (std::uint8_t)((i * 11 + 7) & 0xFF);
            recV[i] = (std::uint8_t)((i * 13 + 31) & 0xFF);
        }
    }
};

pipeline::QuadDistInput makeInput(const Planes& p, int sqSize, int hasUv, int uvMode, int x, int y, int cx,
                                  int cy) {
    pipeline::QuadDistInput in{};
    in.srcY = p.srcY;
    in.srcU = p.srcU;
    in.srcV = p.srcV;
    in.srcYStride = in.recYStride = kYDim;
    in.srcUStride = in.recUStride = kUDim;
    in.srcVStride = in.recVStride = kUDim;
    in.recY = p.recY;
    in.recU = p.recU;
    in.recV = p.recV;
    in.inputOrigin = (std::uint32_t)(y * kYDim + x);
    in.blkOrigin = (std::uint32_t)(y * kYDim + x);
    in.inputCbOrigin = (std::uint32_t)(cy * kUDim + cx);
    in.blkChromaOrigin = (std::uint32_t)(cy * kUDim + cx);
    in.sqSize = sqSize;
    in.hasUv = hasUv != 0;
    in.uvMode = (std::uint8_t)uvMode;
    return in;
}

}  // namespace

TEST_CASE("P3-2 expected_p3rd rd_quad rows replay through calcScrToReconDistPerQuadrant") {
    Rows rows;
    REQUIRE(rows.load(REPO_ROOT "/tools/golden_gen/expected_p3rd.txt"));
    const auto& v = rows.byTag.at("rd_quad");
    REQUIRE(v.size() == 12);
    Planes p;
    for (std::size_t ci = 0; ci < v.size(); ++ci) {
        const auto& r = v[ci];
        REQUIRE(r.size() == 13);
        REQUIRE(r[0] == (long long)ci);
        const pipeline::QuadDistInput in = makeInput(p, (int)r[1], (int)r[3], (int)r[4], (int)r[5], (int)r[6],
                                                     (int)r[7], (int)r[8]);
        std::uint64_t d[4] = {0, 0, 0, 0};
        pipeline::calcScrToReconDistPerQuadrant(in, d);
        for (int q = 0; q < 4; ++q) {
            INFO("rd_quad case " << ci << " quadrant " << q);
            CHECK((long long)d[q] == r[9 + q]);
        }
    }
}

TEST_CASE("P3-2 quadrant order and chroma gates are pinned") {
    // Walk a 32x32 block at (8,8); a single-pixel luma perturbation in each
    // quadrant changes exactly that quadrant's distance (index c + (r << 1)).
    Planes p;
    const int qs = 16;
    const int ox = 8, oy = 8;
    std::uint64_t base[4];
    pipeline::calcScrToReconDistPerQuadrant(makeInput(p, 32, 1, 0, ox, oy, 4, 4), base);
    for (int q = 0; q < 4; ++q) {
        Planes pp = p;
        const int c = q & 1, r = q >> 1;
        const int idx = (oy + r * qs) * kYDim + (ox + c * qs);
        pp.srcY[idx] = (std::uint8_t)(pp.srcY[idx] ^ 0x40);
        std::uint64_t d[4];
        pipeline::calcScrToReconDistPerQuadrant(makeInput(pp, 32, 1, 0, ox, oy, 4, 4), d);
        for (int k = 0; k < 4; ++k) {
            if (k == q) CHECK(d[k] != base[k]);
            else CHECK(d[k] == base[k]);
        }
    }
    // Chroma gates: uvMode 0 and 1 add chroma when quadrant_size > 4; uvMode 2
    // (CHROMA_MODE_2, blind) and has_uv 0 do not.
    std::uint64_t noUv[4], mode0[4], mode1[4], mode2[4];
    pipeline::calcScrToReconDistPerQuadrant(makeInput(p, 32, 0, 0, 8, 8, 4, 4), noUv);
    pipeline::calcScrToReconDistPerQuadrant(makeInput(p, 32, 1, 0, 8, 8, 4, 4), mode0);
    pipeline::calcScrToReconDistPerQuadrant(makeInput(p, 32, 1, 1, 8, 8, 4, 4), mode1);
    pipeline::calcScrToReconDistPerQuadrant(makeInput(p, 32, 1, 2, 8, 8, 4, 4), mode2);
    for (int q = 0; q < 4; ++q) {
        CHECK(mode0[q] > noUv[q]);
        CHECK(mode1[q] == mode0[q]);
        CHECK(mode2[q] == noUv[q]);
    }
    // quadrant_size == 4 (8x8 block) adds no chroma even with has_uv 1 / mode0:
    // the reference guards quadrant_size > 4 (the luma kernel does not support
    // smaller than 4x4, so 4x4 quadrants are luma-only).
    std::uint64_t smallUv[4], smallNoUv[4];
    pipeline::calcScrToReconDistPerQuadrant(makeInput(p, 8, 1, 0, 4, 4, 2, 2), smallUv);
    pipeline::calcScrToReconDistPerQuadrant(makeInput(p, 8, 0, 0, 4, 4, 2, 2), smallNoUv);
    for (int q = 0; q < 4; ++q) CHECK(smallUv[q] == smallNoUv[q]);
}
