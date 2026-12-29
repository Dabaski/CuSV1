// Test-only compiled-SVT intra prediction bridge for the CS4 block oracle.
// Includes the existing verbatim vendor predictor extract (svt_gen.c) through
// composition.c and supplies the few common tables not present there.
#include "composition.c"
#include "shims.h"

void svtd_oracle_predict(uint8_t* dst, int B, int mode, int delta, int nTop, int nTr,
                           int nLeft, int nBl, uint8_t al, const uint8_t* above,
                           const uint8_t* left, int filt_type) {
    static int initialized = 0;
    if (!initialized) {
        svtd_populate_dispatch();
        initialized = 1;
    }
    const TxSize ts = B == 4   ? TX_4X4
                      : B == 8   ? TX_8X8
                      : B == 16  ? TX_16X16
                      : B == 32  ? TX_32X32
                                  : TX_64X64;
    svtd_filt_type = filt_type;
    svtd_call_builder_tx(dst, mode, delta, FILTER_INTRA_MODES, 0, above, nTop, nTr, left,
                          nLeft, nBl, al, ts);
}
