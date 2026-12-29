// Test-only compiled-vendor S=4 luma full-walk golden generator (Slice B2a).
// Emits per-leaf vendor state in Z-order plus final CDF/NA/bitstream hashes.
#include <cstdint>
#include <cstdio>
#include <cstring>

extern "C" {
void cusv1_b2a_init(void);
int cusv1_b2a_run_s4(const uint8_t* src_y);
const int* cusv1_b2a_modes(void);
const int* cusv1_b2a_deltas(void);
const int* cusv1_b2a_tx_types(void);
const int* cusv1_b2a_top_ctx(void);
const int* cusv1_b2a_left_ctx(void);
const int* cusv1_b2a_above_modes(void);
const int* cusv1_b2a_left_modes(void);
const int* cusv1_b2a_n_top(void);
const int* cusv1_b2a_n_tr(void);
const int* cusv1_b2a_n_left(void);
const int* cusv1_b2a_n_bl(void);
const uint32_t* cusv1_b2a_rates(void);
const uint64_t* cusv1_b2a_dists(void);
const uint64_t* cusv1_b2a_costs(void);
const uint16_t* cusv1_b2a_eobs(void);
const int32_t* cusv1_b2a_qcoeff_block(int bidx);
const uint8_t* cusv1_b2a_recon_block(int bidx);
const uint8_t* cusv1_b2a_recon_y(void);
const uint32_t* cusv1_b2a_cdf_hashes(void);
const uint32_t* cusv1_b2a_na_hashes(void);
uint32_t cusv1_b2a_final_cdf_hash(void);
uint32_t cusv1_b2a_final_na_hash(void);
uint32_t cusv1_b2a_bitstream_hash(void);
int cusv1_b2a_bitstream_len(void);
}

int main() {
    std::uint8_t srcY[64 * 64];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            srcY[y * 64 + x] = static_cast<std::uint8_t>((y < 32) ? (y + x + 1) : 0);
    cusv1_b2a_init();
    const int rc = cusv1_b2a_run_s4(srcY);
    if (rc != 0) {
        std::printf("b2a_run_rc=%d\n", rc);
        return 1;
    }

    const int* modes = cusv1_b2a_modes();
    const int* deltas = cusv1_b2a_deltas();
    const int* types = cusv1_b2a_tx_types();
    const int* topCtx = cusv1_b2a_top_ctx();
    const int* leftCtx = cusv1_b2a_left_ctx();
    const int* aboveMode = cusv1_b2a_above_modes();
    const int* leftMode = cusv1_b2a_left_modes();
    const int* nTop = cusv1_b2a_n_top();
    const int* nTr = cusv1_b2a_n_tr();
    const int* nLeft = cusv1_b2a_n_left();
    const int* nBl = cusv1_b2a_n_bl();
    const uint32_t* rates = cusv1_b2a_rates();
    const uint64_t* dists = cusv1_b2a_dists();
    const uint64_t* costs = cusv1_b2a_costs();
    const uint16_t* eobs = cusv1_b2a_eobs();
    const uint8_t* reconY = cusv1_b2a_recon_y();
    const uint32_t* cdfHashes = cusv1_b2a_cdf_hashes();
    const uint32_t* naHashes = cusv1_b2a_na_hashes();

    std::printf("svt_b2a_s4_vendor_v1 100 34860\n");
    for (int b = 0; b < 64; ++b) {
        const int by = b / 8;
        const int bx = b % 8;
        std::printf(
            "leaf %d %d %d %d %d %d %d %d %d %d %d %d %d %d %u %llu %llu %u %u %u\n", b, bx,
            by, topCtx[b], leftCtx[b], aboveMode[b], leftMode[b], nTop[b], nTr[b], nLeft[b],
            nBl[b], modes[b], deltas[b], types[b], rates[b],
            (unsigned long long)dists[b], (unsigned long long)costs[b], (unsigned)eobs[b],
            cdfHashes[b], naHashes[b]);
    }
    for (int b = 0; b < 64; ++b) {
        std::printf("qcoeff %d", b);
        const std::int32_t* q = cusv1_b2a_qcoeff_block(b);
        for (int i = 0; i < 64; ++i) std::printf(" %d", q[i]);
        std::printf("\n");
    }
    for (int b = 0; b < 64; ++b) {
        std::printf("recon %d", b);
        const std::uint8_t* r = cusv1_b2a_recon_block(b);
        for (int i = 0; i < 64; ++i) std::printf(" %d", (int)r[i]);
        std::printf("\n");
    }
    std::printf("recon_y");
    for (int i = 0; i < 64 * 64; ++i) std::printf(" %d", (int)reconY[i]);
    std::printf("\n");
    std::printf("final %d %u %u %u\n", cusv1_b2a_bitstream_len(),
                cusv1_b2a_bitstream_hash(), cusv1_b2a_final_cdf_hash(),
                cusv1_b2a_final_na_hash());
    return 0;
}
