#include <doctest.h>
#include <resize.h>
#include <superres.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

// A11F: the resize.c superres/resize decision surface not in AN21/RS2.
// Integer outputs are pinned EXACTLY; the SCALE_NUMERATOR constant is 8
// (definitions.h:1430).

// ---------------------------------------------------------------------------
// T1 (A11F R1): svt_aom_get_denom_idx (resize.c:1444-:1447) and
// coded_to_superres_mi (resize.h:71-73). Hand-derived: denom 8 -> idx 0,
// denom 16 -> idx 8; coded_to_superres_mi(mi, denom) =
// (mi * denom + 4) / 8 - the rounding bias is SCALE_NUMERATOR/2.
// ---------------------------------------------------------------------------
TEST_CASE("getDenomIdx subtracts the numerator and codedToSuperresMi rounds") {
    CHECK(resize::getDenomIdx(8) == 0);
    CHECK(resize::getDenomIdx(9) == 1);
    CHECK(resize::getDenomIdx(16) == 8);
    CHECK(resize::codedToSuperresMi(0, 16) == 0);   // (0 + 4) / 8 = 0
    CHECK(resize::codedToSuperresMi(1, 16) == 2);   // (16 + 4) / 8 = 2
    CHECK(resize::codedToSuperresMi(7, 8) == 7);    // (56 + 4) / 8 = 7
    CHECK(resize::codedToSuperresMi(9, 8) == 9);    // (72 + 4) / 8 = 9
    // A case where mi*denom mod 8 is in [5,7]: the rounding bias is the
    // only thing lifting (45 + 4) / 8 to 6 over the truncated 45 / 8 = 5.
    // denom 9 is an admissible superres denom (SCALE_NUMERATOR..2*SN).
    CHECK(resize::codedToSuperresMi(5, 9) == 6);    // (45 + 4) / 8 = 6
}



// ---------------------------------------------------------------------------
// T2 (A11F R2a): the 1D forward DCT kernels duplicated into l11 because l11
// cannot link l3 (the SYM1 wb-trio precedent): fdct4
// (transforms.c:162-:194) and fdct16 (:268-:420) plus round_shift /
// round_shift_array (inv_transforms.h:265-:268, inv_transforms.c:2449-:2464)
// and half_btf (inv_transforms.h:270-:291). Both kernels are MECHANICALLY
// EXTRACTED (byte-identical bodies, renames applied).
//
// Oracles, in strength order:
//  1. SOURCE-TEXT IDENTITY: the reference's fdct4/fdct16 spans are parsed
//     from transforms.c at runtime, tokenized, normalized by the rename map
//     (svt_av1_fdctN_new -> fdctN, cospi_arr -> cospiRow, half_btf ->
//     halfBtf, std:: dropped) and diffed token-for-token against the port
//     source - the extracted bodies cannot drift from the reference.
//  2. Hand-derived constant anchors over the diff-verified cospi values
//     (cospi[32]@13 = 5793, NOT full scale 8192 - the first draft of this
//     test got that wrong and the anchors were recomputed):
//     fdct4({c,c,c,c})[0] = (23172c + 4096) >> 13, fdct4[k>0] = 0
//     (stage 1 gives {2c, 2c, 0, 0}; only the [0] butterfly is nonzero and
//     the stage-3 reorder keeps zeros at [1..3]).
//     fdct16({c}*16)[0] = (46336c + 2048) >> 12, fdct16[k>0] = 0
//     (stage 1-3 butterflies sum 8c into [0]; the stage-4 DC butterfly is
//     half_btf(cospi32@12, 8c, cospi32@12, 8c) = (2896*16c + 2048) >> 12;
//     a constant maps to DC only).
//  3. The cospi rows diff against inv_transforms.c (RC1 pattern).
// ---------------------------------------------------------------------------
namespace {

std::vector<std::string> tokenize(const std::string& body) {
    std::vector<std::string> tokens;
    std::string cur;
    for (const char c : body) {
        if (std::isalnum((unsigned char)c) || c == '_') {
            cur += c;
        } else {
            if (!cur.empty()) {
                tokens.push_back(cur);
                cur.clear();
            }
            if (!std::isspace((unsigned char)c)) {
                tokens.push_back(std::string(1, c));
            }
        }
    }
    if (!cur.empty()) tokens.push_back(cur);
    return tokens;
}

std::string spanOf(const std::string& text, const std::string& sig) {
    const std::size_t at = text.find(sig);
    REQUIRE_MESSAGE(at != std::string::npos, sig);
    const std::size_t open = text.find('{', at);
    REQUIRE(open != std::string::npos);
    int depth = 0;
    std::size_t i = open;
    do {
        if (text[i] == '{') {
            ++depth;
        } else if (text[i] == '}') {
            --depth;
        }
        ++i;
    } while (depth > 0 && i < text.size());
    return text.substr(at, i - at);
}

std::vector<std::string> normalizedTokens(const std::string& body) {
    std::vector<std::string> tokens = tokenize(body);
    for (std::string& t : tokens) {
        if (t == "svt_av1_fdct4_new") {
            t = "fdct4";
        } else if (t == "svt_av1_fdct16_new") {
            t = "fdct16";
        } else if (t == "cospi_arr") {
            t = "cospiRow";
        } else if (t == "half_btf") {
            t = "halfBtf";
        }
    }
    // drop std:: (the port qualifies the std types, the reference uses bare)
    std::vector<std::string> out;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (tokens[i] == "std" && i + 2 < tokens.size() && tokens[i + 1] == ":" &&
            tokens[i + 2] == ":") {
            i += 2;  // skip BOTH '::' chars (the tokenizer emits one token each)
            continue;
        }
        out.push_back(tokens[i]);
    }
    return out;
}

}  // namespace

TEST_CASE("fdct4 and fdct16 source text matches the reference token for token") {
    std::ifstream f(std::string(REPO_ROOT) +
                    "/third_party/SVT-AV1/Source/Lib/Codec/transforms.c", std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "transforms.c");
    const std::string ref((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::ifstream p(REPO_ROOT "/src/l11_resize/superres.cpp", std::ios::binary);
    REQUIRE_MESSAGE(p.good(), "superres.cpp");
    const std::string port((std::istreambuf_iterator<char>(p)), std::istreambuf_iterator<char>());

    const std::vector<std::string> ref4 = normalizedTokens(spanOf(ref, "void svt_av1_fdct4_new("));
    const std::vector<std::string> port4 = normalizedTokens(spanOf(port, "void fdct4("));
    REQUIRE(ref4.size() == port4.size());
    for (std::size_t i = 0; i < ref4.size(); ++i) {
        CHECK_MESSAGE(ref4[i] == port4[i], "fdct4 token ", (int)i, " differs");
    }

    const std::vector<std::string> ref16 = normalizedTokens(spanOf(ref, "void svt_av1_fdct16_new("));
    const std::vector<std::string> port16 = normalizedTokens(spanOf(port, "void fdct16("));
    REQUIRE(ref16.size() == port16.size());
    for (std::size_t i = 0; i < ref16.size(); ++i) {
        CHECK_MESSAGE(ref16[i] == port16[i], "fdct16 token ", (int)i, " differs");
    }
}

TEST_CASE("fdct4 constant anchor over the diff-verified cospi values") {
    // fdct4({c,c,c,c})[0] = (23172c + 4096) >> 13 with cospi[32]@13 = 5793.
    struct Case { int32_t c; int32_t dc; };
    const Case cases[] = {{1, 3}, {7, 20}, {-13, -37}, {100, 283}};
    for (const Case& tc : cases) {
        const int32_t in[4] = {tc.c, tc.c, tc.c, tc.c};
        int32_t out[4];
        resize::fdct4(in, out, 13, nullptr);
        CHECK(out[0] == tc.dc);
        CHECK(out[1] == 0);
        CHECK(out[2] == 0);
        CHECK(out[3] == 0);
    }
}

TEST_CASE("fdct16 constant anchor over the diff-verified cospi values") {
    // fdct16({c}*16)[0] = (46336c + 2048) >> 12 with cospi[32]@12 = 2896.
    struct Case { int32_t c; int32_t dc; };
    const Case cases[] = {{1, 11}, {5, 57}, {-9, -102}, {64, 724}};
    for (const Case& tc : cases) {
        int32_t in[16];
        for (auto& v : in) {
            v = tc.c;
        }
        int32_t out[16];
        resize::fdct16(in, out, 12, nullptr);
        CHECK(out[0] == tc.dc);
        for (int i = 1; i < 16; ++i) {
            CHECK(out[i] == 0);
        }
    }
}

TEST_CASE("roundShift and roundShiftArray match the reference semantics") {
    // round_shift: (value + (1 << (bit-1))) >> bit, bit >= 1.
    CHECK(resize::roundShift(5, 1) == 3);    // (5+1)>>1
    CHECK(resize::roundShift(4, 1) == 2);    // (4+1)>>1 = 2
    CHECK(resize::roundShift(-5, 1) == -2);  // (-5+1)>>1 = -2 (arithmetic)
    CHECK(resize::roundShift(7, 2) == 2);    // (7+2)>>2 = 2
    // round_shift_array: bit 0 no-op; bit > 0 rounds; bit < 0 scales up.
    int32_t arr[4] = {5, -5, 100, -100};
    resize::roundShiftArray(arr, 4, 0);
    CHECK(arr[0] == 5);
    CHECK(arr[1] == -5);
    CHECK(arr[2] == 100);
    CHECK(arr[3] == -100);
    int32_t arr2[2] = {5, -5};
    resize::roundShiftArray(arr2, 2, 1);
    CHECK(arr2[0] == 3);
    CHECK(arr2[1] == -2);
    int32_t arr3[2] = {3, -3};
    resize::roundShiftArray(arr3, 2, -2);
    CHECK(arr3[0] == 12);
    CHECK(arr3[1] == -12);
}

TEST_CASE("the extracted cospi rows match inv_transforms.c entry for entry") {
    std::ifstream f(std::string(REPO_ROOT) +
                    "/third_party/SVT-AV1/Source/Lib/Codec/inv_transforms.c", std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "inv_transforms.c");
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::size_t at = text.find("svt_aom_eb_av1_cospi_arr_data[7][64] = {");
    REQUIRE(at != std::string::npos);
    // Rows are index n - 10; cos_bit 12 -> row 2, cos_bit 13 -> row 3.
    const int sizes[2] = {12, 13};
    for (int r = 0; r < 2; ++r) {
        std::size_t pos = at;
        // k = 0 is the outer '{' of [7][64] = {; rows are the next opens
        // (row 0 = bit 10, row 1 = bit 11, row 2 = bit 12, row 3 = bit 13).
        for (int k = 0; k <= r + 3; ++k) {
            pos = text.find('{', pos + 1);
            REQUIRE(pos != std::string::npos);
        }
        const std::size_t end = text.find('}', pos);
        REQUIRE(end != std::string::npos);
        const std::string body = text.substr(pos + 1, end - pos - 1);
        std::vector<int> ref;
        std::string num;
        for (const char c : body) {
            if (c >= '0' && c <= '9') {
                num += c;
            } else if (!num.empty()) {
                ref.push_back(std::atoi(num.c_str()));
                num.clear();
            }
        }
        if (!num.empty()) ref.push_back(std::atoi(num.c_str()));
        REQUIRE((int)ref.size() == 64);
        const int32_t* port = resize::cospiRow(sizes[r]);
        for (int i = 0; i < 64; ++i) {
            CHECK_EQ(port[i], ref[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// T3 (A11F R2b): the TX_16X4 DCT_DCT specialization of
// av1_tranform_two_d_core_c (transforms.c:2398-:2469) as configured by
// svt_aom_transform_config (:2494-:2510): no flips, shift {2,-1,0}
// (fwd_txfm_shift_ls[TX_16X4]), cos_bit_col 13 (fdct4) / cos_bit_row 12
// (fdct16) from fwd_cos_bit_col/row[2][0] (transforms.c:19-:22), rect_type
// = get_rect_tx_log_ratio(16, 4) = 2 so the sqrt2 stage is dead.
//
// Oracles: a test-side recomposition of the core loop over the LANDED
// resize::fdct4/fdct16/roundShiftArray (the core bookkeeping - shifts,
// scratch aliasing, column/row order - is the independently transcribed
// part), constant-block anchors derived through the composition
// (c = 1 -> 68, c = 2 -> 136, c = 3 -> 192; the derivation chain is in the
// assertions' comment) and the zero block.
// ---------------------------------------------------------------------------
namespace {

void coreOracle(const int16_t* input, uint32_t inputStride, int32_t* output) {
    // The H_DCT specialization (see the fwdDct2d16x4 comment): IDENTITY4
    // columns (the sqrt2-scaled identity kernel) + DCT16 rows at cos_bit 13.
    // The first draft of this oracle read H_DCT as DCT_DCT (DCT4 columns,
    // cos_bit 12 rows) - the misreading the independent compiled-SVT golden
    // (expected_a11.txt tx164 lines) caught in BOTH this oracle and the port.
    int32_t buf[16 * 4];
    for (int32_t c = 0; c < 16; ++c) {
        // temp_in = output (the reference's scratch aliasing)
        for (int32_t r = 0; r < 4; ++r) {
            output[r] = input[r * inputStride + c];
        }
        resize::roundShiftArray(output, 4, -2);
        for (int32_t i = 0; i < 4; ++i) {
            output[4 + i] = resize::roundShift((std::int64_t)output[i] * 5793, 12);
        }
        resize::roundShiftArray(output + 4, 4, 1);
        for (int32_t r = 0; r < 4; ++r) {
            buf[r * 16 + c] = output[4 + r];
        }
    }
    for (int32_t r = 0; r < 4; ++r) {
        resize::fdct16(buf + r * 16, output + r * 16, 13, nullptr);
        resize::roundShiftArray(output + r * 16, 16, 0);
    }
}

// Deterministic LCG in the test (independent of the port's lcg twin).
std::uint32_t testLcg(std::uint32_t& state) {
    state = (std::uint32_t)(state * 1103515245ULL + 12345);
    return (state / 65536) % 32768;
}

}  // namespace

TEST_CASE("fwdDct2d16x4 zero block transforms to zero") {
    int16_t in[64] = {0};
    int32_t out[64];
    for (int i = 0; i < 64; ++i) {
        out[i] = 0x7ABCDEF0;
    }
    resize::fwdDct2d16x4(in, 16, out);
    for (int i = 0; i < 64; ++i) {
        CHECK(out[i] == 0);
    }
}

// The old "constant block maps to the DC coefficient only" case with the
// hand-derived DC values {68, 136, 192} is RETIRED: its derivation read
// H_DCT as DCT_DCT (DCT4 columns, cos_bit 12 rows) - the same misreading the
// independent compiled-SVT golden caught in the port itself. The constant
// 1/2/3 blocks are now pinned by the golden's tx164 cases 4-6
// (test_resize_golden.cpp), which replay the compiled SVT C outputs.

TEST_CASE("fwdDct2d16x4 matches the core recomposition oracle over a random band") {
    std::uint32_t seed = 20261116;
    for (int t = 0; t < 24; ++t) {
        int16_t in[64];
        for (auto& v : in) {
            v = (int16_t)(testLcg(seed) % 256);
        }
        int32_t out[64];
        int32_t expect[64];
        resize::fwdDct2d16x4(in, 16, out);
        coreOracle(in, 16, expect);
        for (int i = 0; i < 64; ++i) {
            CHECK_EQ(out[i], expect[i]);
        }
    }
    // A strided variant: 16x4 block inside a wider plane.
    seed = 20261117;
    int16_t plane[20 * 8];
    for (auto& v : plane) {
        v = (int16_t)(testLcg(seed) % 256);
    }
    int32_t out[64];
    int32_t expect[64];
    resize::fwdDct2d16x4(plane + 1 * 20 + 2, 20, out);
    coreOracle(plane + 1 * 20 + 2, 20, expect);
    for (int i = 0; i < 64; ++i) {
        CHECK_EQ(out[i], expect[i]);
    }
}

// ---------------------------------------------------------------------------
// T4 (A11F R2c): analyze_hor_freq (resize.c:1165-:1210). The
// pcs->enhanced_pic wall is threaded as scalars (in, width, height,
// y_stride); H_DCT = DCT_DCT resolves to the landed fwdDct2d16x4.
// Oracles: a test-side recomposition of the accumulation + the cumulative
// fold (resize.c:1179-:1208 transcribed independently), the n == 0
// dead-frame path (1e+20), and a hand-derived constant-frame anchor
// (constant input -> DC-only coefficients -> zero AC energies; energy[k]
// after the fold equals sum_{j>=k} e[j] with e[] all zero).
// ---------------------------------------------------------------------------
namespace {

void analyzeOracle(const std::uint8_t* in, std::int32_t width, std::int32_t height,
                   std::int32_t yStride, double* energy) {
    std::uint64_t freqEnergy[16] = {0};
    int32_t coeff[16 * 4];
    int16_t src16[16 * 4];
    int n = 0;
    for (int i = 0; i < height - 4; i += 4) {
        for (int j = 0; j < width - 16; j += 16) {
            for (int ii = 0; ii < 4; ++ii) {
                for (int jj = 0; jj < 16; ++jj) {
                    src16[ii * 16 + jj] = in[(i + ii) * yStride + (j + jj)];
                }
            }
            resize::fwdDct2d16x4(src16, 16, coeff);
            for (int k = 1; k < 16; ++k) {
                const std::uint64_t thisEnergy = ((std::int64_t)coeff[k] * coeff[k]) +
                    ((std::int64_t)coeff[k + 16] * coeff[k + 16]) +
                    ((std::int64_t)coeff[k + 32] * coeff[k + 32]) +
                    ((std::int64_t)coeff[k + 48] * coeff[k + 48]);
                freqEnergy[k] += (thisEnergy + 2) >> 2;  // ROUND_POWER_OF_TWO(x, 2) = (x + 2) >> 2
            }
            n++;
        }
    }
    if (n) {
        for (int k = 1; k < 16; ++k) {
            energy[k] = (double)freqEnergy[k] / n;
        }
        for (int k = 14; k > 0; --k) {
            energy[k] += energy[k + 1];
        }
    } else {
        for (int k = 1; k < 16; ++k) {
            energy[k] = 1e+20;
        }
    }
}

}  // namespace

TEST_CASE("analyzeHorFreq zero AC energies for a constant frame and 1e+20 for the dead frame") {
    // 20x8: exactly one 16x4 block; constant 40 -> DC-only -> all AC 0.
    std::vector<std::uint8_t> img(20 * 8, 40);
    double energy[16] = {0};
    resize::analyzeHorFreq(img.data(), 20, 8, 20, energy);
    for (int k = 1; k < 16; ++k) {
        CHECK(energy[k] == 0.0);
    }
    // width <= 16: no block -> the 1e+20 fallback.
    std::vector<std::uint8_t> small(16 * 8, 77);
    double energy2[16] = {0};
    resize::analyzeHorFreq(small.data(), 16, 8, 16, energy2);
    for (int k = 1; k < 16; ++k) {
        CHECK(energy2[k] == 1e+20);
    }
    // height <= 4: same.
    std::vector<std::uint8_t> flat(32 * 4, 9);
    double energy3[16] = {0};
    resize::analyzeHorFreq(flat.data(), 32, 4, 32, energy3);
    CHECK(energy3[1] == 1e+20);
}

TEST_CASE("analyzeHorFreq matches the recomposition oracle over a random band") {
    std::uint32_t seed = 20261118;
    const std::int32_t width = 40, height = 24;
    std::vector<std::uint8_t> img((std::size_t)width * height);
    for (auto& v : img) {
        v = (std::uint8_t)(testLcg(seed) % 256);
    }
    double energy[16] = {0};
    double expect[16] = {0};
    resize::analyzeHorFreq(img.data(), width, height, width, energy);
    analyzeOracle(img.data(), width, height, width, expect);
    for (int k = 1; k < 16; ++k) {
        CHECK_EQ(energy[k], expect[k]);
    }
    // Non-trivial content: the energies are not all zero.
    CHECK(expect[1] > 0.0);
}

// ---------------------------------------------------------------------------
// T5 (A11F R3): the qindex/energy threshold family -
// svt_aom_get_frame_update_type (resize.c:1261-:1281),
// get_energy_by_q2_thresh (:1218-:1234),
// av1_superres_in_recode_allowed (:1235-:1243) and
// get_superres_denom_from_qindex_energy (:1246-:1259). The consumed
// pcs/scs/rc fields are threaded as scalars (the AMVP1 pattern):
// frameType (definitions.h:1585-:1590: KEY 0 / INTER 1 / INTRA_ONLY 2 /
// S 3), hierarchicalLevels, temporalLayerIndex, framesToKey,
// superresMode, superresAutoSearchType. The SvtAv1FrameUpdateType values
// are EbSvtAv1Enc.h:181-:190 (KF 0, LF 1, GF 2, ARF 3, OVERLAY 4,
// INTNL_OVERLAY 5, INTNL_ARF 6). The threshold defines (:1212-:1215):
// KEYFRAME_SOLO 0.012, KEYFRAME 0.008, ARFFRAME 0.008, AC 0.2.
// convert_qindex_to_q is the 8-bit svt_aom_ac_quant_qtx(q, 0, 8) / 4.0
// (rc_process.c:185-:189) over the mechanically extracted ac_qlookup row.
// ---------------------------------------------------------------------------
namespace {

std::vector<int> parseNumbers(const std::string& body) {
    std::vector<int> ref;
    std::string num;
    for (const char c : body) {
        if (c >= '0' && c <= '9') {
            num += c;
        } else if (!num.empty()) {
            ref.push_back(std::atoi(num.c_str()));
            num.clear();
        }
    }
    if (!num.empty()) ref.push_back(std::atoi(num.c_str()));
    return ref;
}

}  // namespace

TEST_CASE("the extracted ac_qlookup row matches inv_transforms.c entry for entry") {
    std::ifstream f(std::string(REPO_ROOT) +
                    "/third_party/SVT-AV1/Source/Lib/Codec/inv_transforms.c", std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "inv_transforms.c");
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::size_t at = text.find("static const int16_t ac_qlookup_QTX[QINDEX_RANGE] = {");
    REQUIRE(at != std::string::npos);
    const std::size_t start = text.find('{', at) + 1;
    const std::size_t end = text.find("};", start);
    REQUIRE(end != std::string::npos);
    const std::vector<int> ref = parseNumbers(text.substr(start, end - start));
    REQUIRE((int)ref.size() == 256);
    for (int i = 0; i < 256; ++i) {
        CHECK_EQ(resize::acQuantQtx(i, 0, 8), (std::int16_t)ref[i]);
    }
    // The clamp branches are dead in the 0..255 sweep above; pin them at
    // the boundaries (the table is strictly increasing, so a wrong clamp
    // bound lands one row off) and the unsupported-depth default.
    CHECK(resize::acQuantQtx(260, 0, 8) == resize::acQuantQtx(255, 0, 8));
    CHECK(resize::acQuantQtx(255, 3, 8) == resize::acQuantQtx(255, 0, 8));
    CHECK(resize::acQuantQtx(-3, 0, 8) == resize::acQuantQtx(0, 0, 8));
    CHECK(resize::acQuantQtx(2, -5, 8) == resize::acQuantQtx(0, 0, 8));
    CHECK(resize::acQuantQtx(100, 0, 10) == -1);
    // convert_qindex_to_q is ac_quant_qtx / 4.0 (rc_process.c:185-:198);
    // qindex 0 pins the /4 scale over the diff-verified table[0] = 4.
    CHECK(resize::convertQindexToQ(0, 8) == 1.0);
    CHECK(resize::convertQindexToQ(255, 8) == ref[255] / 4.0);
}

TEST_CASE("getFrameUpdateType enumerates the full key/level matrix") {
    // KEY_FRAME -> KF_UPDATE (0) regardless of the levels.
    CHECK(resize::getFrameUpdateType(0, 3, 0) == 0);
    CHECK(resize::getFrameUpdateType(0, 0, 0) == 0);
    // hierarchical_levels == 0 -> LF_UPDATE (1).
    CHECK(resize::getFrameUpdateType(1, 0, 1) == 1);
    // levels > 0: temporal_layer_index 0 -> ARF (3); index == levels -> LF (1);
    // otherwise INTNL_ARF (6).
    CHECK(resize::getFrameUpdateType(1, 3, 0) == 3);
    CHECK(resize::getFrameUpdateType(1, 3, 3) == 1);
    CHECK(resize::getFrameUpdateType(1, 3, 1) == 6);
    CHECK(resize::getFrameUpdateType(1, 3, 2) == 6);
}

TEST_CASE("getEnergyByQ2Thresh pins the four threshold defines") {
    // ARF -> 0.008 regardless of frames_to_key.
    CHECK(resize::getEnergyByQ2Thresh(5, 3) == 0.008);
    // KF with frames_to_key > 1 -> 0.008; KF solo (<= 1) -> 0.012.
    CHECK(resize::getEnergyByQ2Thresh(2, 0) == 0.008);
    CHECK(resize::getEnergyByQ2Thresh(1, 0) == 0.012);
    CHECK(resize::getEnergyByQ2Thresh(0, 0) == 0.012);
}

TEST_CASE("superresInRecodeAllowed requires AUTO with a non-SOLO search type") {
    CHECK(resize::superresInRecodeAllowed(4, 0) == 1);  // AUTO + ALL
    CHECK(resize::superresInRecodeAllowed(4, 1) == 1);  // AUTO + DUAL
    CHECK(resize::superresInRecodeAllowed(4, 2) == 0);  // AUTO + SOLO
    CHECK(resize::superresInRecodeAllowed(3, 0) == 0);  // QTHRES + ALL
    CHECK(resize::superresInRecodeAllowed(0, 0) == 0);  // NONE
}


TEST_CASE("getSuperresDenomFromQindexEnergy scans down to the first energy above thresh") {
    // Loop shape (resize.c:1252-:1256): k = 16 down to 9 INCLUSIVE; if no
    // break, k exits at 8. denom = 24 - k, so the reachable range is
    // [8, 16]. tq = threshq * q^2 with q = acQtx(qindex)/4; tp = threshp *
    // energy[1]; thresh = min(tq, tp). The cases below set threshq/threshp
    // so the thresholds are round numbers independent of the q table value.
    // All-zero energies: thresh = min(tq, 0) = 0; no break -> k = 8 ->
    // denom = 16.
    double energy[16] = {0};
    CHECK(resize::getSuperresDenomFromQindexEnergy(100, energy, 1e9, 1e9) == 16);
    // tq governs at 100: threshq = 100 / q^2 so tq = 100.0 (q from the
    // diff-verified table through the landed convertQindexToQ).
    const double q100 = resize::convertQindexToQ(100, 8);
    const double threshq100 = 100.0 / (q100 * q100);
    double top[16] = {0};
    top[1] = 1e9;
    top[15] = 101.0;
    CHECK(resize::getSuperresDenomFromQindexEnergy(100, top, threshq100, 1e-6) == 8);
    // break at k = 10 (energy[9] = 101 > 100) -> denom = 14.
    double mid[16] = {0};
    mid[1] = 1e9;
    mid[9] = 101.0;
    CHECK(resize::getSuperresDenomFromQindexEnergy(100, mid, threshq100, 1e-6) == 14);
    // No break below the top: energy[8] = 99 <= 100 and everything above it
    // is 99 too -> k exits at 8 -> 16.
    double low[16] = {0};
    low[1] = 1e9;
    for (int k = 8; k < 16; ++k) {
        low[k] = 99.0;
    }
    CHECK(resize::getSuperresDenomFromQindexEnergy(100, low, threshq100, 1e-6) == 16);
    // tp governs: energy[1] = 1 -> tp = 0.2; energies all 1 -> break at
    // k = 16 -> 8.
    double tiny[16] = {0};
    for (int k = 1; k < 16; ++k) {
        tiny[k] = 1.0;
    }
    CHECK(resize::getSuperresDenomFromQindexEnergy(100, tiny, 1e9, 0.2) == 8);
}

// ---------------------------------------------------------------------------
// T6 (A11F R4): get_superres_denom_for_qindex (resize.c:1283-:1322) and
// calc_superres_params (:1329-:1417). Carrier-able fields threaded: the
// pcs carrier (frm_hdr frame_type / allow_intrabc /
// allow_screen_content_tools, hierarchical_levels, temporal_layer_index,
// picture_qp, superres_denom_array[9], superres_total_recode_loop,
// superres_recode_loop) and the cfg scalars (superres_mode / denom /
// kf_denom / qthres / kf_qthres / auto_search_type) + the scs
// superres_mode/auto_search_type pair for the recode check. The
// quantizer_to_qindex table (md_process.c:20-:23) is mechanically
// extracted; frame_is_intra_only is entropy_coding.h:61-:63; lcg_rand16
// (random.h:23-:31, the reference's own static INLINE header copy)
// duplicated; the SUPERRES_RANDOM static seed (34567,
// resize.c:1334) is threaded as an explicit seed cell owned by the caller
// (named deviation - the reference's function-local static).
// ---------------------------------------------------------------------------
namespace {

std::vector<int> parseNumbers2(const std::string& body) {
    std::vector<int> ref;
    std::string num;
    for (const char c : body) {
        if (c >= '0' && c <= '9') {
            num += c;
        } else if (!num.empty()) {
            ref.push_back(std::atoi(num.c_str()));
            num.clear();
        }
    }
    if (!num.empty()) ref.push_back(std::atoi(num.c_str()));
    return ref;
}

}  // namespace

TEST_CASE("the extracted quantizer_to_qindex table matches md_process.c entry for entry") {
    std::ifstream f(std::string(REPO_ROOT) +
                    "/third_party/SVT-AV1/Source/Lib/Codec/md_process.c", std::ios::binary);
    REQUIRE_MESSAGE(f.good(), "md_process.c");
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::size_t at = text.find("const uint8_t quantizer_to_qindex[64] = {");
    REQUIRE(at != std::string::npos);
    const std::size_t start = text.find('{', at) + 1;
    const std::size_t end = text.find("};", start);
    REQUIRE(end != std::string::npos);
    const std::vector<int> ref = parseNumbers2(text.substr(start, end - start));
    REQUIRE((int)ref.size() == 64);
    for (int i = 0; i < 64; ++i) {
        CHECK_EQ(resize::kQuantizerToQindex[i], (std::uint8_t)ref[i]);
    }
}

TEST_CASE("lcgRand16 duplicates the reference header inline copy") {
    // random.h:23-:31: the first draw from seed 34567 (resize.c:1334),
    // hand-computed: state = state * 1103515245 + 12345; rand16 =
    // (state / 65536) % 32768. The helper parameter defeats constant
    // folding so the truncation is a runtime op (C4310).
    auto trunc32 = [](std::uint64_t v) { return (std::uint32_t)v; };
    std::uint32_t s = 34567;
    const std::uint32_t next = trunc32(34567ULL * 1103515245ULL + 12345);
    CHECK(resize::lcgRand16(&s) == (next / 65536) % 32768);
    CHECK(s == next);
}

TEST_CASE("getSuperresDenomForQindex gates on the update type and the kf/arf enables") {
    // The energy scan consumes the carrier's enhanced-picture fields; a
    // constant 20x8 frame gives all-zero AC energies -> no-break denom 16.
    resize::SuperresPcsCarrier pcs{};
    std::vector<std::uint8_t> img(20 * 8, 40);
    pcs.enhancedY = img.data();
    pcs.enhancedWidth = 20;
    pcs.enhancedHeight = 8;
    pcs.enhancedYStride = 20;
    resize::SuperresCfgCarrier cfg{};
    cfg.superresMode = 0;  // no recode nudge
    cfg.superresAutoSearchType = 0;

    // Non intra-eligible frame (INTER, levels 0 -> LF): SCALE_NUMERATOR.
    pcs.frameType = 1;
    pcs.hierarchicalLevels = 0;
    pcs.temporalLayerIndex = 1;
    CHECK(resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 1) == 8);
    // KF with sr_kf disabled -> SCALE_NUMERATOR.
    pcs.frameType = 0;
    CHECK(resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 0, 1) == 8);
    // KF enabled: the all-zero-energy scan path.
    CHECK(resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 1) == 16);
    // ARF (levels 3, layer 0) with sr_arf enabled.
    pcs.frameType = 1;
    pcs.hierarchicalLevels = 3;
    pcs.temporalLayerIndex = 0;
    CHECK(resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 1) == 16);
    // ARF with sr_arf disabled -> SCALE_NUMERATOR.
    CHECK(resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 0) == 8);
    // recode-allowed nudge: superres_mode AUTO (4) + ALL (0) forces
    // denom >= 9.
    CHECK(resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 1) == 16);
    cfg.superresMode = 4;
    CHECK(resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 1) == 16);
    // AUTO + DUAL keeps the nudge too (>= 9); the all-zero energies already
    // give 16 so the nudge is invisible here - drive a 9-forcing case:
    // energy[15] > 0 with the rest zero breaks at k = 16 -> 8, nudged to 9.
    std::vector<std::uint8_t> img2(20 * 8, 0);
    img2[0] = 255;  // nonzero block -> nonzero energies
    pcs.enhancedY = img2.data();
    cfg.superresMode = 4;
    cfg.superresAutoSearchType = 1;
    const std::uint8_t d1 = resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 1);
    CHECK(d1 >= 9);
    // SOLO: no nudge.
    cfg.superresAutoSearchType = 2;
    const std::uint8_t d2 = resize::getSuperresDenomForQindex(&pcs, &cfg, 100, 1, 1);
    CHECK(d2 <= 8);
}

TEST_CASE("calcSuperresParams routes every mode band") {
    resize::SuperresPcsCarrier pcs{};
    pcs.frameType = 0;
    resize::SuperresCfgCarrier cfg{};
    resize::SuperresOutCarrier out{};
    out.superresDenom = 0xAA;

    // allow_intrabc -> early return with the recode loops zeroed and the
    // denom untouched (the reference returns before touching spr_params).
    pcs.allowIntrabc = 1;
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(pcs.superresTotalRecodeLoop == 0);
    CHECK(pcs.superresRecodeLoop == 0);
    pcs.allowIntrabc = 0;

    // SUPERRES_NONE -> SCALE_NUMERATOR.
    cfg.superresMode = 0;
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(out.superresDenom == 8);

    // SUPERRES_FIXED: KEY frame -> cfg_kf_denom; non-key -> cfg_denom.
    cfg.superresMode = 1;
    cfg.superresKfDenom = 12;
    cfg.superresDenom = 10;
    pcs.frameType = 0;  // KEY
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(out.superresDenom == 12);
    pcs.frameType = 1;  // INTER
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(out.superresDenom == 10);

    // SUPERRES_RANDOM: the LCG band [8, 16] from the caller-owned seed.
    cfg.superresMode = 2;
    std::uint32_t seed = 34567;
    resize::calcSuperresParams(&pcs, cfg, &out, &seed);
    CHECK(out.superresDenom >= 8);
    CHECK(out.superresDenom <= 16);
    CHECK(seed != 34567);  // consumed
    // The exact draw, from a test-side transcription of random.h:23-:31
    // (state = state * 1103515245 + 12345; / 65536 % 32768) and the
    // resize.c:1334 seed 34567 with the resize.c:1354 shape % 9 + 8. This
    // pins the band, not just its bounds.
    {
        // The truncating helper defeats constant folding (C4310), the
        // same pattern the lcgRand16 case uses.
        auto trunc32 = [](std::uint64_t v) { return (std::uint32_t)v; };
        const std::uint32_t st = trunc32(34567ULL * 1103515245ULL + 12345);
        const std::uint8_t wantRandom = (std::uint8_t)((st / 65536) % 32768 % 9 + 8);
        std::uint32_t seed2 = 34567;
        resize::calcSuperresParams(&pcs, cfg, &out, &seed2);
        CHECK(out.superresDenom == wantRandom);
    }

    // SUPERRES_QTHRESH: screen content tools -> SCALE_NUMERATOR regardless
    // of q; otherwise the q <= qthresh band holds the numerator.
    cfg.superresMode = 3;
    pcs.allowScreenContentTools = 1;
    pcs.pictureQp = 0;  // qindex 0 <= qthresh
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(out.superresDenom == 8);
    pcs.allowScreenContentTools = 0;
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(out.superresDenom == 8);
    // The q == qthresh boundary: qp 1 -> q = 4, kf_qthres 1 -> 4, so the
    // <= holds the numerator (a strict < would take the energy path).
    {
        std::vector<std::uint8_t> imgQ(20 * 8, 40);
        pcs.enhancedY = imgQ.data();
        pcs.enhancedWidth = 20;
        pcs.enhancedHeight = 8;
        pcs.enhancedYStride = 20;
        pcs.frameType = 0;  // KEY
        pcs.pictureQp = 1;  // q = kQuantizerToQindex[1] = 4
        cfg.superresKfQthres = 1;  // qthresh = 4 -> q == qthresh
        cfg.superresQthres = 10;
        resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
        CHECK(out.superresDenom == 8);
        // Strictly above: q = 8 > 4 -> the energy scan runs (constant
        // picture -> the no-break denom 16).
        pcs.pictureQp = 2;
        resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
        CHECK(out.superresDenom == 16);
        // INTRA_ONLY (frame_type 2) is intra-only for the qthresh pick:
        // with kf_qthres 0 the q = 20 band is above it -> the energy path;
        // the INTER control with qthres 40 (cfg qthres 10) stays at 8.
        pcs.frameType = 2;  // INTRA_ONLY_FRAME
        pcs.hierarchicalLevels = 3;  // -> ARF update, passes the gate
        pcs.temporalLayerIndex = 0;
        pcs.pictureQp = 5;  // q = 20
        cfg.superresKfQthres = 0;
        resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
        CHECK(out.superresDenom == 16);
        pcs.frameType = 1;  // INTER -> qthresh = kQuantizerToQindex[10] = 40
        resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
        CHECK(out.superresDenom == 8);
        pcs.hierarchicalLevels = 0;
        pcs.temporalLayerIndex = 0;
        pcs.pictureQp = 0;
    }

    // SUPERRES_AUTO_DUAL: denom != SCALE_NUMERATOR -> the two-loop band
    // fills the denom array. A constant 20x8 picture gives all-zero AC
    // energies -> denom 16 (pcs.picture_qp = 199 -> qindex 249 per the
    // table; the q > qthresh band with qthresh 0 -> the energy scan runs)
    // scan runs).
    std::vector<std::uint8_t> img3(20 * 8, 40);
    pcs.enhancedY = img3.data();
    pcs.enhancedWidth = 20;
    pcs.enhancedHeight = 8;
    pcs.enhancedYStride = 20;
    cfg.superresMode = 4;
    cfg.superresAutoSearchType = 1;
    pcs.pictureQp = 40;  // qindex(kQuantizerToQindex[40]) = 160
    pcs.frameType = 0;  // KEY -> update type KF
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(pcs.superresTotalRecodeLoop == 2);
    CHECK(pcs.superresDenomArray[0] == 16);
    CHECK(pcs.superresDenomArray[1] == 8);
    CHECK(out.superresDenom == 16);
}

TEST_CASE("calcSuperresParams AUTO_ALL fills the whole denom array for KF and ARF") {
    resize::SuperresPcsCarrier pcs{};
    pcs.frameType = 0;  // KEY
    pcs.pictureQp = 40;  // qindex(kQuantizerToQindex[40]) = 160
    // A constant picture: all-zero AC energies -> the energy scan denom is
    // the no-break 16.
    std::vector<std::uint8_t> img4(20 * 8, 40);
    pcs.enhancedY = img4.data();
    pcs.enhancedWidth = 20;
    pcs.enhancedHeight = 8;
    pcs.enhancedYStride = 20;
    resize::SuperresCfgCarrier cfg{};
    cfg.superresMode = 4;
    cfg.superresAutoSearchType = 0;  // ALL
    resize::SuperresOutCarrier out{};
    resize::calcSuperresParams(&pcs, cfg, &out, nullptr);
    CHECK(pcs.superresTotalRecodeLoop == 9);
    for (std::uint32_t i = 0; i < 8; ++i) {
        CHECK(pcs.superresDenomArray[i] == 9 + i);
    }
    CHECK(pcs.superresDenomArray[8] == 8);
    CHECK(out.superresDenom == 9);
    // ARF frames take the same path.
    pcs.frameType = 1;
    pcs.hierarchicalLevels = 3;
    pcs.temporalLayerIndex = 0;
    resize::SuperresOutCarrier out2{};
    resize::calcSuperresParams(&pcs, cfg, &out2, nullptr);
    CHECK(pcs.superresTotalRecodeLoop == 9);
    // LF frames (levels 0) are not eligible: no array fill, recode loop 0.
    pcs.hierarchicalLevels = 0;
    pcs.temporalLayerIndex = 1;
    resize::SuperresOutCarrier out3{};
    resize::calcSuperresParams(&pcs, cfg, &out3, nullptr);
    CHECK(pcs.superresTotalRecodeLoop == 0);
}

// ---------------------------------------------------------------------------
// SR4a-1 (W22/A11): dimension_is_ok (resize.c:1930-1932) - the innermost pure
// predicate of the validate_size_scales chain. Returns
// (resized_dim * SCALE_NUMERATOR >= orig_dim * denom / 2) with integer,
// left-to-right arithmetic (multiply, then truncating divide). SCALE_NUMERATOR
// = 8 (kScaleNumerator). The (17,1,1) case pins the truncating floor (17/2 ->
// 8, where a real 8.5 or a ceiling would fail 8 >= thresh); the (17,3,3) case
// pins the left-to-right precedence ((17*3)/2 = 25, where orig*(denom/2) = 17
// would wrongly pass 24 >= 17).
// ---------------------------------------------------------------------------
TEST_CASE("dimensionIsOk enumerates the resized*8 >= orig*denom/2 boundary") {
    // Equality boundary: resized*8 == orig*denom/2 -> true (>=).
    CHECK(resize::dimensionIsOk(16, 8, 8) == 1);  // 64 >= 16*8/2 = 64
    CHECK(resize::dimensionIsOk(2, 1, 8) == 1);   // 8 >= 2*8/2 = 8
    // Above the boundary -> true.
    CHECK(resize::dimensionIsOk(8, 8, 8) == 1);   // 64 >= 32
    // Below the boundary -> false.
    CHECK(resize::dimensionIsOk(32, 8, 8) == 0);  // 64 >= 128 fails
    // Truncating floor: orig*denom odd floors (17/2 -> 8, not 8.5).
    CHECK(resize::dimensionIsOk(17, 1, 1) == 1);  // 8 >= 8 (floor)
    // Left-to-right precedence: (orig*denom)/2, not orig*(denom/2).
    CHECK(resize::dimensionIsOk(17, 3, 3) == 0);  // 24 >= 25 fails
}

// ---------------------------------------------------------------------------
// SR4a-2 (W22/A11): dimensions_are_ok (resize.c:1936-1940) - consumes
// dimension_is_ok (SR4a-1). Width-only check ("Only need to check the width,
// as scaling is horizontal only", resize.c:1937): oheight is ignored via the
// reference's own (void)oheight, and the result is
// dimension_is_ok(owidth, rsz->encoding_width, rsz->superres_denom).
// ---------------------------------------------------------------------------
TEST_CASE("dimensionsAreOk checks width only and ignores oheight") {
    // encodingWidth=8, superresDenom=8: 8*8=64 >= owidth*8/2 = owidth*4.
    resize::SuperresParams p8{8, 8, 8};
    // Above the width threshold -> 1.
    CHECK(resize::dimensionsAreOk(8, 0, p8) == 1);
    // Equality boundary: owidth=16 -> 64 >= 64 -> 1.
    CHECK(resize::dimensionsAreOk(16, 0, p8) == 1);
    // Below: owidth=17 -> 64 >= 68 fails -> 0.
    CHECK(resize::dimensionsAreOk(17, 0, p8) == 0);
    // oheight is ignored: any oheight gives the same result.
    CHECK(resize::dimensionsAreOk(8, 500, p8) == 1);
    CHECK(resize::dimensionsAreOk(17, 500, p8) == 0);
    // encodingWidth=16, superresDenom=16: 16*8=128 >= owidth*16/2 = owidth*8.
    resize::SuperresParams p16{16, 16, 16};
    CHECK(resize::dimensionsAreOk(16, 0, p16) == 1);  // 128 >= 128
    CHECK(resize::dimensionsAreOk(32, 0, p16) == 0);  // 128 >= 256 fails
}

// ---------------------------------------------------------------------------
// SR4a-3 (W22/A11): validate_size_scales (resize.c:1944-1997). The reference
// calls calculate_scaled_size_helper (super_res.c:51-70) directly at
// resize.c:1967-1968, :1974-1975 and :1988-1989; l11 cannot link l10_filters
// (the av1_core-only design at CMakeLists.txt:3), so the port threads the
// helper as a function parameter - a NAMED signature deviation. The stand-in
// below is a 1:1 port of super_res.c:51-70 (cited to those exact lines) and is
// a TEST MOCK, not a production restatement. The production caller
// (svt_aom_init_resize_picture, resize.c:2052) binds
// l10_filters::super_res::calculateScaledSizeHelper; until then the seam is
// unwired (expected, coverage-only).
// ---------------------------------------------------------------------------
namespace {

// 1:1 port of calculate_scaled_size_helper (super_res.c:51-70). TEST MOCK for
// the validateSizeScales callback seam - not production code. denom 8 is the
// no-op (== SCALE_NUMERATOR); denom in [1,7] or [9,16] scales with the min-16
// clamp (original < 16 keeps the original via the min_dim floor); denom 17 is
// the 3/4 branch; denom > 17 is a no-op.
void scaledSizeHelperStandIn(std::uint16_t* dim, std::uint8_t denom) {
    if (denom != resize::kScaleNumerator && denom <= resize::kScaleDenominatorMax) {
        const std::int32_t minDim = std::min<std::int32_t>(16, *dim);
        *dim = (std::uint16_t)((*dim * (std::int32_t)resize::kScaleNumerator + denom / 2) / denom);
        *dim = (std::uint16_t)std::max<std::int32_t>(*dim, minDim);
    } else if (denom == resize::kScaleThreeQuater) {
        *dim = (std::uint16_t)((3 + (*dim * 3)) >> 2);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// SR4a-3: the early return (dimensions_are_ok already true) and the B4 no-alter
// branch (neither mode is RANDOM -> return 0). Hand-traced against resize.c:
// :1946-1948 (early return before *resize_denom is written) and :1992-1995
// (B4). DIVIDE_AND_ROUND(x, y) = ((x + (y >> 1)) / y) at resize.c:29.
// ---------------------------------------------------------------------------
TEST_CASE("validateSizeScales early-returns and returns 0 when neither scale is RANDOM") {
    // Early return: dimensionsAreOk(64,64,{64,64,8}) = 64*8=512 >= 64*8/2=256
    // -> 1, so the function returns 1 before *resize_denom is written; the
    // sentinel 99 must survive untouched (resize.c:1946-1948).
    {
        resize::SuperresParams rsz{64, 64, 8};
        std::uint8_t resizeDenom = 99;
        const std::int32_t r = resize::validateSizeScales(
            resize::RESIZE_NONE, resize::SUPERRES_NONE, 64, 64, &rsz, &resizeDenom,
            scaledSizeHelperStandIn);
        CHECK(r == 1);
        CHECK(resizeDenom == 99);
        CHECK(rsz.encodingWidth == 64);
        CHECK(rsz.encodingHeight == 64);
        CHECK(rsz.superresDenom == 8);
    }
    // B4: dimensionsAreOk(128,128,{64,64,16}) = 64*8=512 >= 128*16/2=1024 -> 0,
    // so no early return. *resize_denom = max(DIVIDE_AND_ROUND(128*8, 64),
    // DIVIDE_AND_ROUND(128*8, 64)) = max((1024+32)/64, (1024+32)/64) = 16.
    // Neither mode is RANDOM -> the else branch returns 0 (resize.c:1992-1995)
    // with rsz unaltered.
    {
        resize::SuperresParams rsz{64, 64, 16};
        std::uint8_t resizeDenom = 0;
        const std::int32_t r = resize::validateSizeScales(
            resize::RESIZE_NONE, resize::SUPERRES_NONE, 128, 128, &rsz, &resizeDenom,
            scaledSizeHelperStandIn);
        CHECK(r == 0);
        CHECK(resizeDenom == 16);
        CHECK(rsz.encodingWidth == 64);
        CHECK(rsz.encodingHeight == 64);
        CHECK(rsz.superresDenom == 16);
    }
    // B4 variant: the branch conditions test only "== RESIZE_RANDOM" and
    // "== SUPERRES_RANDOM", so RESIZE_DYNAMIC(3) + SUPERRES_QTHRESH(3) are
    // also non-RANDOM and take the same no-alter path - pins the dichotomy
    // beyond NONE/FIXED (the range-enumeration rule).
    {
        resize::SuperresParams rsz{64, 64, 16};
        std::uint8_t resizeDenom = 0;
        const std::int32_t r = resize::validateSizeScales(
            resize::RESIZE_DYNAMIC, resize::SUPERRES_QTHRESH, 128, 128, &rsz,
            &resizeDenom, scaledSizeHelperStandIn);
        CHECK(r == 0);
        CHECK(resizeDenom == 16);
    }
}

// ---------------------------------------------------------------------------
// SR4a-3: the three RANDOM branches (B1/B2/B3) of the 2x2 mode matrix
// (resize.c:1954-1991). Each vector is hand-traced; the helper stand-in above
// is exercised through B2 and B3 (denom 14-16 scaling).
// ---------------------------------------------------------------------------
TEST_CASE("validateSizeScales adjusts scales through the helper seam in the RANDOM branches") {
    // B1 (resize != RANDOM, superres == RANDOM, resize.c:1954-1961): only
    // superres_denom is altered. dimensionsAreOk(128,128,{64,64,16}) = 0;
    // *resize_denom = 16; superres_denom = (2*8*8)/16 = 8; then
    // dimensionsAreOk(128,128,{64,64,8}) = 64*8=512 >= 128*8/2=512 -> 1, so
    // the inner decrement guard is skipped and the function returns 1.
    {
        resize::SuperresParams rsz{64, 64, 16};
        std::uint8_t resizeDenom = 0;
        const std::int32_t r = resize::validateSizeScales(
            resize::RESIZE_FIXED, resize::SUPERRES_RANDOM, 128, 128, &rsz,
            &resizeDenom, scaledSizeHelperStandIn);
        CHECK(r == 1);
        CHECK(resizeDenom == 16);         // B1 does not touch *resize_denom
        CHECK(rsz.superresDenom == 8);   // (2*8*8)/16
        CHECK(rsz.encodingWidth == 64);  // B1 does not touch the encoding dims
        CHECK(rsz.encodingHeight == 64);
    }
    // B2 (resize == RANDOM, superres != RANDOM, resize.c:1962-1977):
    // *resize_denom is recomputed from superres_denom, the encoding dims are
    // reset to owidth/owidth and scaled through the helper.
    // dimensionsAreOk(512,512,{128,128,8}) = 128*8=1024 >= 512*8/2=2048 -> 0.
    // Initial *resize_denom = max((4096+64)/128, (4096+64)/128) = 32; then
    // *resize_denom = (2*8*8)/8 = 16; helper(512, 16) = (512*8+8)/16 = 256
    // (min_dim = min(16,512) = 16 does not bind); then
    // dimensionsAreOk(512,512,{256,256,8}) = 256*8=2048 >= 2048 -> 1, so the
    // inner decrement guard is skipped.
    {
        resize::SuperresParams rsz{128, 128, 8};
        std::uint8_t resizeDenom = 0;
        const std::int32_t r = resize::validateSizeScales(
            resize::RESIZE_RANDOM, resize::SUPERRES_FIXED, 512, 512, &rsz,
            &resizeDenom, scaledSizeHelperStandIn);
        CHECK(r == 1);
        CHECK(resizeDenom == 16);
        CHECK(rsz.encodingWidth == 256);
        CHECK(rsz.encodingHeight == 256);
        CHECK(rsz.superresDenom == 8);  // B2 does not touch superres_denom
    }
    // B3 (both RANDOM, resize.c:1978-1991): the do/while decrements the larger
    // denom and re-scales the encoding dims through the helper until
    // dimensions_are_ok holds or both denoms floor at SCALE_NUMERATOR.
    // dimensionsAreOk(64,64,{33,33,9}) = 33*8=264 >= 64*9/2=288 -> 0.
    // Initial *resize_denom = max((512+16)/33, (512+16)/33) = 16.
    // iter1: 16 > 9 -> *resize_denom = 15; enc reset to 64; helper(64,15) =
    //        (512+7)/15 = 34; dimensionsAreOk(64,64,{34,34,9}) = 272 >= 288
    //        -> 0 and (15 > 8 || 9 > 8) -> loop.
    // iter2: 15 > 9 -> *resize_denom = 14; enc reset to 64; helper(64,14) =
    //        (512+7)/14 = 37; dimensionsAreOk(64,64,{37,37,9}) = 296 >= 288
    //        -> 1, exit.
    {
        resize::SuperresParams rsz{33, 33, 9};
        std::uint8_t resizeDenom = 0;
        const std::int32_t r = resize::validateSizeScales(
            resize::RESIZE_RANDOM, resize::SUPERRES_RANDOM, 64, 64, &rsz,
            &resizeDenom, scaledSizeHelperStandIn);
        CHECK(r == 1);
        CHECK(resizeDenom == 14);
        CHECK(rsz.encodingWidth == 37);
        CHECK(rsz.encodingHeight == 37);
        CHECK(rsz.superresDenom == 9);  // B3 decremented *resize_denom twice
    }
}

// ---------------------------------------------------------------------------
// SR4b: calculate_next_resize_scale (resize.c:1877-1926). The reference's
// function-static seed (56789, resize.c:1879) is threaded as a caller-owned
// cell (the calcSuperresParams precedent, superres.cpp:523-535); the scs/pcs
// walls are threaded as the ResizeScaleCarrier. The RANDOM draws are checked
// against an independent transcription of random.h:23-31 (the lcgRand16
// case's oracle pattern) and pin the cell advancement.
// ---------------------------------------------------------------------------

TEST_CASE("calculateNextResizeScale returns the numerator for NONE and the unknown modes") {
    // resize.c:1886-1888 (RESIZE_NONE -> SCALE_NUMERATOR) and :1922-1923
    // (outer default: svt_aom_assert_err(0, "unknown resize mode") - the
    // print wall is dropped and the assert is dead under NDEBUG, so the
    // default falls through returning the initial new_denom). The seed cell
    // is untouched off the RANDOM paths.
    std::uint32_t seed = 56789;
    resize::ResizeScaleCarrier in{};
    in.resizeKfDenom = 12;
    in.resizeDenom = 10;
    in.pendingResizeDenom = 16;
    in.scaleKfDenom = 14;
    in.scaleDenom = 16;

    in.resizeMode = 0 /* RESIZE_NONE */;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 8);

    // The null-cell tolerance (the calcSuperresParams fallback): the NONE
    // path never reads the seed, so the result is deterministic.
    CHECK(resize::calculateNextResizeScale(in, nullptr) == 8);

    // The outer default: an out-of-alphabet mode. Its assert(0) is the
    // reference contract in Debug; the fall-through return 8 is only the
    // NDEBUG behavior, so pin that in Release only.
#ifdef NDEBUG
    in.resizeMode = 5;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 8);
    CHECK(seed == 56789);
#endif
}

TEST_CASE("calculateNextResizeScale picks the kf or the inter denom for FIXED") {
    // resize.c:1889-1895: KEY_FRAME -> cfg->resize_kf_denom, else
    // cfg->resize_denom.
    std::uint32_t seed = 56789;
    resize::ResizeScaleCarrier in{};
    in.resizeMode = 1 /* RESIZE_FIXED */;
    in.resizeKfDenom = 12;
    in.resizeDenom = 10;

    in.frameType = 0 /* KEY_FRAME */;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 12);

    in.frameType = 1 /* INTER_FRAME */;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 10);
    CHECK(seed == 56789);  // untouched off the RANDOM paths
}

TEST_CASE("calculateNextResizeScale draws and advances the caller-owned seed for RANDOM") {
    // resize.c:1896-1898 (RESIZE_RANDOM) and :1914-1916 (RESIZE_RANDOM_ACCESS
    // + scale_mode RESIZE_RANDOM): new_denom = lcg_rand16(&seed) % 9 + 8.
    // The expected draws use an independent transcription of random.h:23-31;
    // the first draw from the reference's static seed hand-computes to
    // state = 3954412010, draw = 27571, denom = 12.
    auto trunc32 = [](std::uint64_t v) { return (std::uint32_t)v; };
    std::uint32_t seed = 56789;
    resize::ResizeScaleCarrier in{};

    in.resizeMode = 2 /* RESIZE_RANDOM */;
    const std::uint32_t state1 = trunc32(56789ULL * 1103515245ULL + 12345);
    CHECK(resize::calculateNextResizeScale(in, &seed) ==
          (std::uint8_t)((state1 / 65536) % 32768 % 9 + 8));
    CHECK(seed == state1);  // the cell advanced exactly once

    // The chained second draw off the advanced cell (RANDOM_ACCESS path).
    in.resizeMode = 4 /* RESIZE_RANDOM_ACCESS */;
    in.scaleMode = 2 /* RESIZE_RANDOM */;
    const std::uint32_t state2 = trunc32((std::uint64_t)state1 * 1103515245ULL + 12345);
    CHECK(resize::calculateNextResizeScale(in, &seed) ==
          (std::uint8_t)((state2 / 65536) % 32768 % 9 + 8));
    CHECK(seed == state2);
}

TEST_CASE("calculateNextResizeScale reads the pending denom and the resize_evt triple") {
    // resize.c:1899-1901 (RESIZE_DYNAMIC -> resize_pending_params.resize_denom)
    // and :1902-1921 (RESIZE_RANDOM_ACCESS: the inner switch on
    // resize_evt.scale_mode - NONE :1904-1906, FIXED :1907-1913 (KF ->
    // scale_kf_denom, else scale_denom, both uint32 narrowed to uint8),
    // RANDOM :1914-1916, default :1917-1918 dead under NDEBUG -> falls
    // through returning the initial numerator).
    std::uint32_t seed = 56789;
    resize::ResizeScaleCarrier in{};
    in.pendingResizeDenom = 16;
    in.scaleKfDenom = 14;

    in.resizeMode = 3 /* RESIZE_DYNAMIC */;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 16);

    in.resizeMode = 4 /* RESIZE_RANDOM_ACCESS */;
    in.scaleMode = 0 /* RESIZE_NONE */;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 8);

    in.scaleMode = 1 /* RESIZE_FIXED */;
    in.frameType = 0 /* KEY_FRAME */;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 14);  // KF -> scale_kf_denom

    in.frameType = 1 /* INTER_FRAME */;
    in.scaleDenom = 300;  // the uint32 -> uint8 narrowing truncates: 300 % 256 = 44
    CHECK(resize::calculateNextResizeScale(in, &seed) == 44);

    // The inner default: assert(0) in Debug; the fall-through to the
    // numerator is NDEBUG-only behavior.
#ifdef NDEBUG
    in.scaleMode = 5;
    CHECK(resize::calculateNextResizeScale(in, &seed) == 8);
    CHECK(seed == 56789);
#endif
}

// ---------------------------------------------------------------------------
// SR6a: svt_aom_use_scaled_rec_refs_if_needed (resize.c:1822-1834) +
// svt_aom_use_scaled_source_refs_if_needed (resize.c:1841-1856) - the
// width-match pointer swaps over the caller-owned slot arrays. The arrays
// are EbPictureBufferDesc*[NUM_SR_SCALES + 1][NUM_RESIZE_SCALES + 1] =
// [9][10] (reference_object.h:24 rec, :78-80 source trio;
// definitions.h:1433-1434: NUM_SR_SCALES 8, NUM_RESIZE_SCALES 9 - the
// resize index 9 is the 3/4 dynamic scale). getDenomIdx(d) = d - 8
// (superres.cpp:24-27), so denom 8/16/17 -> idx 0/8/9. The widths thread
// as uint16 scalars (the reference field is uint16_t, pic_buffer_desc.h:95).
// ---------------------------------------------------------------------------

TEST_CASE("useScaledRecRefsIfNeeded swaps only on width mismatch") {
    // resize.c:1824 the gate (*ref_pic)->width != input_pic->width;
    // :1825-1826 the two getDenomIdx calls; :1827 hbd_md UNUSED; :1829 the
    // NULL assert (dead under NDEBUG); :1830 the swap; :1833 the trailing
    // width assert (dead under NDEBUG, not portable through the opaque
    // contract - omitted, named deviation).
    std::uint8_t current = 0, slotA = 0, slotB = 0, slotC = 0;
    void* slots[9][10] = {};
    slots[2][3] = &slotA;
    slots[0][8] = &slotB;
    slots[5][9] = &slotC;

    // Equal widths: no swap, even with a sentinel at the computed slot.
    void* refPic = &current;
    resize::useScaledRecRefsIfNeeded(100, 100, 10, 11, &refPic, slots, 0);
    CHECK(refPic == &current);

    // Mismatch: superresDenom 10 -> srIdx 2, resizeDenom 11 -> rsIdx 3.
    refPic = &current;
    resize::useScaledRecRefsIfNeeded(100, 200, 10, 11, &refPic, slots, 0);
    CHECK(refPic == &slotA);

    // Boundary denoms: superresDenom 8 -> srIdx 0, resizeDenom 16 -> rsIdx 8.
    refPic = &current;
    resize::useScaledRecRefsIfNeeded(100, 200, 8, 16, &refPic, slots, 0);
    CHECK(refPic == &slotB);

    // The 3/4 dynamic resize denom 17 -> rsIdx 9 (definitions.h:1434).
    refPic = &current;
    resize::useScaledRecRefsIfNeeded(100, 200, 13, 17, &refPic, slots, 0);
    CHECK(refPic == &slotC);

    // hbd_md is threaded but UNUSED (:1827): a nonzero value changes nothing.
    refPic = &current;
    resize::useScaledRecRefsIfNeeded(100, 200, 10, 11, &refPic, slots, 1);
    CHECK(refPic == &slotA);
}

TEST_CASE("useScaledSourceRefsIfNeeded swaps the trio only on width mismatch") {
    // resize.c:1845 the gate, :1846-1847 the two getDenomIdx calls, :1849
    // the NULL assert on the padded slot only (quarter/sixteenth are NOT
    // asserted - faithful), :1851-1853 the three swaps, :1855 the trailing
    // width assert (same named deviation). No hbd_md parameter (the
    // reference has none here).
    std::uint8_t current = 0, padded = 0, quarter = 0, sixteenth = 0;
    std::uint8_t paddedB = 0, quarterB = 0, sixteenthB = 0;
    void* paddedSlots[9][10] = {};
    void* quarterSlots[9][10] = {};
    void* sixteenthSlots[9][10] = {};
    paddedSlots[2][3] = &padded;
    quarterSlots[2][3] = &quarter;
    sixteenthSlots[2][3] = &sixteenth;
    paddedSlots[5][9] = &paddedB;
    quarterSlots[5][9] = &quarterB;
    sixteenthSlots[5][9] = &sixteenthB;

    // Equal widths: no swap on any of the three pointers.
    void* refPic = &current;
    void* quarterRef = &current;
    void* sixteenthRef = &current;
    resize::useScaledSourceRefsIfNeeded(100, 100, 10, 11, &refPic, &quarterRef, &sixteenthRef,
                                        paddedSlots, quarterSlots, sixteenthSlots);
    CHECK(refPic == &current);
    CHECK(quarterRef == &current);
    CHECK(sixteenthRef == &current);

    // Mismatch: the trio swaps from the three arrays at [2][3]; the arrays
    // hold distinct sentinels, so each swap is individually pinned.
    refPic = &current;
    quarterRef = &current;
    sixteenthRef = &current;
    resize::useScaledSourceRefsIfNeeded(100, 200, 10, 11, &refPic, &quarterRef, &sixteenthRef,
                                        paddedSlots, quarterSlots, sixteenthSlots);
    CHECK(refPic == &padded);
    CHECK(quarterRef == &quarter);
    CHECK(sixteenthRef == &sixteenth);

    // The 3/4 row: superresDenom 13 -> srIdx 5, resizeDenom 17 -> rsIdx 9.
    refPic = &current;
    quarterRef = &current;
    sixteenthRef = &current;
    resize::useScaledSourceRefsIfNeeded(100, 200, 13, 17, &refPic, &quarterRef, &sixteenthRef,
                                        paddedSlots, quarterSlots, sixteenthSlots);
    CHECK(refPic == &paddedB);
    CHECK(quarterRef == &quarterB);
    CHECK(sixteenthRef == &sixteenthB);
}
