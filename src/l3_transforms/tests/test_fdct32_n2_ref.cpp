#include <doctest.h>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

#include "transform.h"

// Replays stdout from golden_fdct32_n2, which calls the pinned vendored
// svt_av1_fdct32_new_N2 in tools/golden_gen/main_fdct32_n2.c.
TEST_CASE("fdct32N2 matches the compiled vendored SVT-AV1 oracle") {
    const char* rel = "tools/golden_gen/expected_fdct32_n2.txt";
    std::ifstream f(std::string(REPO_ROOT "/") + rel, std::ios::binary);
    REQUIRE_MESSAGE(f.good(), rel);
    const std::string expected((std::istreambuf_iterator<char>(f)),
                                std::istreambuf_iterator<char>());
    std::istringstream lines(expected);
    std::string header, inputLine;
    REQUIRE(std::getline(lines, header));
    REQUIRE(header == "fdct32_n2_vendor_v1");
    REQUIRE(std::getline(lines, inputLine));

    std::istringstream values(inputLine);
    std::string label;
    values >> label;
    REQUIRE(label == "input");
    std::int32_t input[64];
    for (std::int32_t& value : input) {
        REQUIRE(static_cast<bool>(values >> value));
    }

    for (int cosBit : {11, 12, 13}) {
        CAPTURE(cosBit);
        std::string cosLine, outputLine;
        REQUIRE(std::getline(lines, cosLine));
        REQUIRE(cosLine == "cos_bit " + std::to_string(cosBit));
        REQUIRE(std::getline(lines, outputLine));

        std::int32_t output[64];
        for (std::int32_t& value : output) value = 0x12345678;
        transforms::fdct32N2(input, output, cosBit, nullptr);

        std::ostringstream got;
        got << "output";
        for (int i = 0; i < 32; ++i) got << " " << output[i];
        REQUIRE_MESSAGE(got.str() == outputLine,
                         "fdct32N2 differs from the compiled vendor oracle");
    }
}
