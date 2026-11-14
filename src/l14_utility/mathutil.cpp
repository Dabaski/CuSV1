#include <cmath>
#include <cstring>
#include <mathutil.h>
#include <utility.h>

namespace l14_utility {

// linsolve - mathutils.h:22-65 verbatim.
std::int32_t linsolve(std::int32_t n, double* A, std::int32_t stride, double* b, double* x) {
    const double tiny_near_zero = 1.0E-16;
    std::int32_t i, j, k;
    double c;
    // Forward elimination
    for (k = 0; k < n - 1; k++) {
        // Bring the largest magnitude to the diagonal position
        for (i = n - 1; i > k; i--) {
            if (std::fabs(A[(i - 1) * stride + k]) < std::fabs(A[i * stride + k])) {
                for (j = 0; j < n; j++) {
                    c                       = A[i * stride + j];
                    A[i * stride + j]       = A[(i - 1) * stride + j];
                    A[(i - 1) * stride + j] = c;
                }
                c        = b[i];
                b[i]     = b[i - 1];
                b[i - 1] = c;
            }
        }
        for (i = k; i < n - 1; i++) {
            if (std::fabs(A[k * stride + k]) < tiny_near_zero) {
                return 0;
            }
            c = A[(i + 1) * stride + k] / A[k * stride + k];
            for (j = 0; j < n; j++) {
                A[(i + 1) * stride + j] -= c * A[k * stride + j];
            }
            b[i + 1] -= c * b[k];
        }
    }
    // Backward substitution
    for (i = n - 1; i >= 0; i--) {
        if (std::fabs(A[i * stride + i]) < tiny_near_zero) {
            return 0;
        }
        c = 0;
        for (j = i + 1; j <= n - 1; j++) {
            c += A[i * stride + j] * x[j];
        }
        x[i] = (b[i] - c) / A[i * stride + i];
    }

    return 1;
}

// leastSquares* - mathutils.h:90-108 verbatim.
void leastSquaresInit(double* mat, double* y, int n) {
    std::memset(mat, 0, n * n * sizeof(double));
    std::memset(y, 0, n * sizeof(double));
}

void leastSquaresAccumulate(double* mat, double* y, const double* a, double b, int n) {
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            mat[i * n + j] += a[i] * a[j];
        }
    }
    for (int i = 0; i < n; i++) {
        y[i] += a[i] * b;
    }
}

std::int32_t leastSquaresSolve(double* mat, double* y, double* x, int n) {
    return linsolve(n, mat, n, y, x);
}

// multiplyMat - mathutils.h:111-125 verbatim.
void multiplyMat(const double* m1, const double* m2, double* res, const std::int32_t m1_rows,
                 const std::int32_t inner_dim, const std::int32_t m2_cols) {
    double sum;

    std::int32_t row, col, inner;
    for (row = 0; row < m1_rows; ++row) {
        for (col = 0; col < m2_cols; ++col) {
            sum = 0;
            for (inner = 0; inner < inner_dim; ++inner) {
                sum += m1[row * inner_dim + inner] * m2[inner * m2_cols + col];
            }
            *(res++) = sum;
        }
    }
}

// svt_ctzll - definitions.h:614-:624, the _MSC_VER branch.
int svtCtzll(std::uint64_t x) {
    unsigned long k;
    _BitScanForward64(&k, x);
    return static_cast<int>(k);
}

// definitions.h / utility.h helpers (MU2).
void memPutLe16(void* vmem, std::int32_t val) {
    std::uint8_t* mem = static_cast<std::uint8_t*>(vmem);

    mem[0] = static_cast<std::uint8_t>((val >> 0) & 0xff);
    mem[1] = static_cast<std::uint8_t>((val >> 8) & 0xff);
}

void memPutLe24(void* vmem, std::int32_t val) {
    std::uint8_t* mem = static_cast<std::uint8_t*>(vmem);

    mem[0] = static_cast<std::uint8_t>((val >> 0) & 0xff);
    mem[1] = static_cast<std::uint8_t>((val >> 8) & 0xff);
    mem[2] = static_cast<std::uint8_t>((val >> 16) & 0xff);
}

void memPutLe32(void* vmem, std::int32_t val) {
    std::uint8_t* mem = static_cast<std::uint8_t*>(vmem);

    mem[0] = static_cast<std::uint8_t>((val >> 0) & 0xff);
    mem[1] = static_cast<std::uint8_t>((val >> 8) & 0xff);
    mem[2] = static_cast<std::uint8_t>((val >> 16) & 0xff);
    mem[3] = static_cast<std::uint8_t>((val >> 24) & 0xff);
}

int svtNumbits(unsigned int x) {
    x = x - ((x >> 1) & 0x55555555u);
    x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
    x = (x + (x >> 4)) & 0x0F0F0F0Fu;
    return (int)((x * 0x01010101u) >> 24);
}

int svtLog2fSafe(std::uint32_t x) {
    return getMsb(x | 1);
}

const std::uint8_t miniGopOffset[5] = {1, 3, 7, 15, 31};

// ------------------------------------------------------------------
// common_utils.c/h remnants (CU1). The two dep tables are duplicates of
// the landed l6 A6C surface (l14 cannot link l6).
// ------------------------------------------------------------------
const TxSize blocksizeToTxsize[BLOCK_SIZES_ALL] = {
    TX_4X4,   // BLOCK_4X4
    TX_4X8,   // BLOCK_4X8
    TX_8X4,   // BLOCK_8X4
    TX_8X8,   // BLOCK_8X8
    TX_8X16,  // BLOCK_8X16
    TX_16X8,  // BLOCK_16X8
    TX_16X16, // BLOCK_16X16
    TX_16X32, // BLOCK_16X32
    TX_32X16, // BLOCK_32X16
    TX_32X32, // BLOCK_32X32
    TX_32X64, // BLOCK_32X64
    TX_64X32, // BLOCK_64X32
    TX_64X64, // BLOCK_64X64
    TX_64X64, // BLOCK_64X128
    TX_64X64, // BLOCK_128X64
    TX_64X64, // BLOCK_128X128
    TX_4X16,  // BLOCK_4X16
    TX_16X4,  // BLOCK_16X4
    TX_8X32,  // BLOCK_8X32
    TX_32X8,  // BLOCK_32X8
    TX_16X64, // BLOCK_16X64
    TX_64X16  // BLOCK_64X16
};

const TxSize txDepthToTxSize[3][22] = {
    // tx_depth 0
    {TX_4X4,   TX_4X8,   TX_8X4,   TX_8X8,   TX_8X16,  TX_16X8,  TX_16X16,
     TX_16X32, TX_32X16, TX_32X32, TX_32X64, TX_64X32, TX_64X64,
     TX_64X64, //TX_64X128,
     TX_64X64, //TX_128X64,
     TX_64X64, //TX_128X128,
     TX_4X16,  TX_16X4,  TX_8X32,  TX_32X8,  TX_16X64, TX_64X16},
    // tx_depth 1:
    {TX_4X4,   TX_4X8,   TX_8X4,   TX_4X4,   TX_8X8,   TX_8X8,   TX_8X8,
     TX_16X16, TX_16X16, TX_16X16, TX_32X32, TX_32X32, TX_32X32,
     TX_64X64, //TX_64X128,
     TX_64X64, //TX_128X64,
     TX_64X64, //TX_128X128,
     TX_4X8,   TX_8X4,   TX_8X16,  TX_16X8,  TX_16X32, TX_32X16},
    // tx_depth 2
    {TX_4X4,   TX_4X8, TX_8X4, TX_8X8, TX_4X4,   TX_4X4,  TX_4X4, TX_8X8, TX_8X8, TX_8X8, TX_16X16, TX_16X16, TX_16X16,
     TX_64X64, //TX_64X128,
     TX_64X64, //TX_128X64,
     TX_64X64, //TX_128X128,
     TX_4X4,   TX_4X4, TX_8X8, TX_8X8, TX_16X16, TX_16X16}};

TxSize av1GetAdjustedTxSize(TxSize tx_size) {
    switch (tx_size) {
    case TX_64X64:
    case TX_64X32:
    case TX_32X64:
        return TX_32X32;
    case TX_64X16:
        return TX_32X16;
    case TX_16X64:
        return TX_16X32;
    default:
        return tx_size;
    }
}

const TxSize ebSubTxSizeMap[TX_SIZES_ALL] = {
    TX_4X4,   // TX_4X4
    TX_4X4,   // TX_8X8
    TX_8X8,   // TX_16X16
    TX_16X16, // TX_32X32
    TX_32X32, // TX_64X64
    TX_4X4,   // TX_4X8
    TX_4X4,   // TX_8X4
    TX_8X8,   // TX_8X16
    TX_8X8,   // TX_16X8
    TX_16X16, // TX_16X32
    TX_16X16, // TX_32X16
    TX_32X32, // TX_32X64
    TX_32X32, // TX_64X32
    TX_4X8,   // TX_4X16
    TX_8X4,   // TX_16X4
    TX_8X16,  // TX_8X32
    TX_16X8,  // TX_32X8
    TX_16X32, // TX_16X64
    TX_32X16, // TX_64X16
};

TxSize av1GetTxSize(std::int32_t bsize, int tx_depth, int plane) {
    if (plane == 0) {
        return txDepthToTxSize[tx_depth][bsize];
    }

    std::uint32_t ss_x = plane > 0 ? 1 : 0;
    std::uint32_t ss_y = plane > 0 ? 1 : 0;
    const BlockSize plane_bsize = getPlaneBlockSize(static_cast<BlockSize>(bsize), (int)ss_x, (int)ss_y);
    TxSize uv_tx = TX_INVALID;
    if (plane_bsize < BLOCK_SIZES_ALL) {
        uv_tx = blocksizeToTxsize[plane_bsize];
    }
    return av1GetAdjustedTxSize(uv_tx);
}

// ------------------------------------------------------------------
// random.h (RA1).
// ------------------------------------------------------------------
std::uint32_t lcgNext(std::uint32_t* state) {
    *state = static_cast<std::uint32_t>(*state * 1103515245ULL + 12345);
    return *state;
}

std::uint32_t lcgRand16(std::uint32_t* state) {
    return (lcgNext(state) / 65536) % 32768;
}

std::uint32_t lcgRandint(std::uint32_t* state, std::uint32_t n) {
    std::uint64_t v = (static_cast<std::uint64_t>(lcgNext(state)) * n) >> 32;
    return static_cast<std::uint32_t>(v);
}

std::uint32_t lcgRandrange(std::uint32_t* state, std::uint32_t lo, std::uint32_t hi) {
    return lo + lcgRandint(state, hi - lo);
}

void lcgPick(int n, int k, int* out, unsigned int* seed) {
    for (int i = 0; i < k; i++) {
        int v;

        // Inner resampling loop (the reference's goto, restructured as a
        // loop - C++ has a multi-level continue through a flag).
        while (true) {
            v = static_cast<int>(lcgRandint(seed, n));
            bool repeated = false;
            for (int j = 0; j < i; j++) {
                if (v == out[j]) {
                    repeated = true;
                    break;
                }
            }
            if (!repeated) {
                break;
            }
        }

        out[i] = v;
    }
}

// ------------------------------------------------------------------
// definitions.h INLINE helpers (D1c).
// ------------------------------------------------------------------
std::int32_t av1NumPlanes(const ColorConfig* color_info) {
    return color_info->monoChrome ? 1 : MAX_PLANES;
}

}  // namespace l14_utility
