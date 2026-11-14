// svt_log.c pure level predicate (LG1). Independent oracles.
#include <doctest.h>
#include <log.h>

#include <string>

TEST_CASE("logLevelStr maps every level to its string") {
    CHECK(std::string(l14_utility::logLevelStr(l14_utility::SVT_AV1_LOG_FATAL)) == "fatal");
    CHECK(std::string(l14_utility::logLevelStr(l14_utility::SVT_AV1_LOG_ERROR)) == "error");
    CHECK(std::string(l14_utility::logLevelStr(l14_utility::SVT_AV1_LOG_WARN)) == "warn");
    CHECK(std::string(l14_utility::logLevelStr(l14_utility::SVT_AV1_LOG_INFO)) == "info");
    CHECK(std::string(l14_utility::logLevelStr(l14_utility::SVT_AV1_LOG_DEBUG)) == "debug");
}

TEST_CASE("logLevelStr falls through to unknown off the enum") {
    CHECK(std::string(l14_utility::logLevelStr((l14_utility::SvtAv1LogLevel)99)) == "unknown");
    CHECK(std::string(l14_utility::logLevelStr(l14_utility::SVT_AV1_LOG_ALL)) == "unknown");
}

TEST_CASE("the mirrored level values are the API enum order") {
    CHECK(l14_utility::SVT_AV1_LOG_ALL == -1);
    CHECK(l14_utility::SVT_AV1_LOG_FATAL == 0);
    CHECK(l14_utility::SVT_AV1_LOG_ERROR == 1);
    CHECK(l14_utility::SVT_AV1_LOG_WARN == 2);
    CHECK(l14_utility::SVT_AV1_LOG_INFO == 3);
    CHECK(l14_utility::SVT_AV1_LOG_DEBUG == 4);
}
