#include <doctest.h>
#include <resize.h>
#include <superres.h>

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
