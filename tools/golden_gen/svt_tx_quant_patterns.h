// Shared deterministic input patterns for the borrowed SVT transform/quantize
// fixtures. These do not reimplement SVT's SVTRandom/std::rand; they are
// explicit reproducible byte patterns shared by the vendor generator and the
// port replay executable.
// The borrowed SVT test parameter matrices come from third_party/SVT-AV1/test/
// (BSD 2-Clause Clear License; copyright Netflix, Inc. and Alliance for Open
// Media) at pinned commit fd116158a00986d923db8a1fdddd0dbd5fd0e240.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace svt_txq {

inline constexpr int kTxW[19] = {4, 8, 16, 32, 64, 4, 8, 8, 16, 16, 32, 32, 64, 4, 16, 8, 32, 16, 64};
inline constexpr int kTxH[19] = {4, 8, 16, 32, 64, 8, 4, 16, 8, 32, 16, 64, 32, 16, 4, 32, 8, 64, 16};

inline std::uint32_t fnv32(const void* data, std::size_t bytes) {
    const std::uint8_t* p = static_cast<const std::uint8_t*>(data);
    std::uint32_t h = 2166136261u;
    for (std::size_t i = 0; i < bytes; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

inline void fillFwd2d(int pattern, int w, int h, std::int16_t* out) {
    const int n = w * h;
    if (pattern == 0) {
        std::memset(out, 0, static_cast<std::size_t>(n) * sizeof(std::int16_t));
        return;
    }
    for (int i = 0; i < n; ++i) {
        if (pattern == 1) {
            out[i] = static_cast<std::int16_t>(((i * 29 + 7) % 257) - 128);
        } else {
            out[i] = static_cast<std::int16_t>((i & 1) ? 255 : -255);
        }
    }
}

inline void fillInv2d(int pattern, int coeffCount, std::int32_t* coeff) {
    for (int i = 0; i < coeffCount; ++i) {
        if (pattern == 0) {
            coeff[i] = 0;
        } else if (pattern == 1) {
            coeff[i] = ((i * 13 + 5) % 129) - 64;
        } else {
            const std::uint32_t x = static_cast<std::uint32_t>(i) * 2654435761u + 0x9e3779b9u;
            coeff[i] = static_cast<std::int32_t>(x % 2049u) - 1024;
        }
    }
}

inline void fillDst64(std::uint8_t* dst) {
    for (int r = 0; r < 64; ++r) {
        for (int c = 0; c < 64; ++c) {
            dst[r * 64 + c] = static_cast<std::uint8_t>((r * 17 + c * 29 + 13) & 255);
        }
    }
}

inline void fillQuant(int bd, int qindex, int pattern, int n, std::int32_t* coeff) {
    if (pattern == 0) {
        std::memset(coeff, 0, static_cast<std::size_t>(n) * sizeof(std::int32_t));
        return;
    }
    if (pattern == 1) {
        std::memset(coeff, 0, static_cast<std::size_t>(n) * sizeof(std::int32_t));
        coeff[0] = -8191;
        return;
    }
    if (pattern == 2) {
        std::memset(coeff, 0, static_cast<std::size_t>(n) * sizeof(std::int32_t));
        coeff[0] = 511;
        return;
    }
    if (pattern == 3) {
        const std::int64_t limit = (bd == 8) ? 32767 : (static_cast<std::int64_t>(1) << (7 + bd));
        const std::uint64_t span =
            static_cast<std::uint64_t>(2 * limit + 1);
        for (int i = 0; i < n; ++i) {
            const std::uint32_t x =
                static_cast<std::uint32_t>(i) * 1103515245u +
                static_cast<std::uint32_t>(qindex * 12345 + bd * 777);
            coeff[i] = static_cast<std::int32_t>(
                static_cast<std::int64_t>(x % span) - limit);
        }
        return;
    }
    for (int i = 0; i < n; ++i) coeff[i] = 16;
}

inline void fillOneD(int pattern, int n, std::int32_t* io) {
    if (pattern == 0) {
        std::memset(io, 0, static_cast<std::size_t>(n) * sizeof(std::int32_t));
        return;
    }
    for (int i = 0; i < n; ++i) {
        if (pattern == 1) {
            io[i] = ((i * 29 + 7) % 257) - 128;
        } else {
            io[i] = ((i * 37 + 11) % 2049) - 1024;
        }
    }
}

inline void fillFwht(int pattern, int stride, std::int16_t* in) {
    const int n = 4 * stride;
    if (pattern == 0) {
        std::memset(in, 0, static_cast<std::size_t>(n) * sizeof(std::int16_t));
    } else if (pattern == 1) {
        for (int i = 0; i < n; ++i) in[i] = INT16_MIN;
    } else if (pattern == 2) {
        for (int i = 0; i < n; ++i) in[i] = INT16_MAX;
    } else if (pattern == 3) {
        for (int i = 0; i < n; ++i) in[i] = static_cast<std::int16_t>((i & 1) ? INT16_MAX : INT16_MIN);
    } else if (pattern >= 4 && pattern < 20) {
        std::memset(in, 0, static_cast<std::size_t>(n) * sizeof(std::int16_t));
        in[pattern - 4] = INT16_MAX;
    } else {
        for (int i = 0; i < n; ++i) {
            in[i] = static_cast<std::int16_t>(((i * 997 + 123) % 65536) - 32768);
        }
    }
}

inline void fillLevels(int pattern, int w, int h, std::int32_t* coeff) {
    const int n = w * h;
    for (int i = 0; i < n; ++i) {
        if (pattern == 0) {
            coeff[i] = ((i * 29 + 7) % 257) - 128;
        } else {
            coeff[i] = ((i * 37 + 11) % 2049) - 1024;
        }
    }
}

}  // namespace svt_txq
