// svt_log.c pure level predicate (LG1). Independent oracles.
#include <doctest.h>
#include <log.h>

#include <cstdarg>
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

// The default_logger's level gate (svt_log.c:58-:60): print iff
// level <= logger->level. Enumerated over the five printed levels x the
// five filter levels.
TEST_CASE("defaultLoggerLevelGate prints at-or-below the filter level") {
    using l14_utility::SvtAv1LogLevel;
    for (int filter = static_cast<int>(SvtAv1LogLevel::SVT_AV1_LOG_FATAL);
         filter <= static_cast<int>(SvtAv1LogLevel::SVT_AV1_LOG_DEBUG); ++filter) {
        for (int level = static_cast<int>(SvtAv1LogLevel::SVT_AV1_LOG_FATAL);
             level <= static_cast<int>(SvtAv1LogLevel::SVT_AV1_LOG_DEBUG); ++level) {
            // The gate is strict-less-than-or-equal: level <= filter prints.
            CHECK(l14_utility::defaultLoggerLevelGate(static_cast<SvtAv1LogLevel>(level),
                                                      static_cast<SvtAv1LogLevel>(filter)) ==
                  (level <= filter));
        }
    }
}

// The tag prefix format string (svt_log.c:62): "%s[%s]: ".
TEST_CASE("defaultLoggerTagPrefix is the svt_log.c format") {
    CHECK(std::string(l14_utility::defaultLoggerTagPrefix) == "%s[%s]: ");
}

// The SVT_LOG getenv parse range (svt_log.c:112-:114): the level must sit
// in [SVT_AV1_LOG_ALL, SVT_AV1_LOG_DEBUG].
TEST_CASE("isValidLogLevel admits the SVT_LOG parse range") {
    using l14_utility::SvtAv1LogLevel;
    CHECK(l14_utility::isValidLogLevel(-2) == false);
    CHECK(l14_utility::isValidLogLevel(-1));  // SVT_AV1_LOG_ALL
    CHECK(l14_utility::isValidLogLevel(0));
    CHECK(l14_utility::isValidLogLevel(1));
    CHECK(l14_utility::isValidLogLevel(2));
    CHECK(l14_utility::isValidLogLevel(3));
    CHECK(l14_utility::isValidLogLevel(4));   // SVT_AV1_LOG_DEBUG
    CHECK(l14_utility::isValidLogLevel(5) == false);
}

// The SvtAv1LogCallback shape: a va_list-carrying callback assigns to the
// mirror typedef.
static void sampleLogCb(void* context, l14_utility::SvtAv1LogLevel level, const char* tag, const char* fmt,
                        va_list args) {
    (void)context;
    (void)level;
    (void)tag;
    (void)fmt;
    (void)args;
}

TEST_CASE("SvtAv1LogCallback shape matches the API typedef") {
    l14_utility::SvtAv1LogCallback cb = sampleLogCb;
    CHECK(cb != nullptr);
}

// ---- W20/A13 S8: the svt_aom_log va_list forwarder carrier ----
#include <cstdio>

namespace {
struct LogCapture {
    l14_utility::SvtAv1LogLevel level;
    std::string tag;
    std::string text;
    bool called;
};
void captureCb(void* context, l14_utility::SvtAv1LogLevel level, const char* tag, const char* fmt, va_list args) {
    LogCapture* cap = static_cast<LogCapture*>(context);
    cap->called = true;
    cap->level = level;
    cap->tag = tag ? tag : "";
    char buf[128];
    vsnprintf(buf, sizeof(buf), fmt, args);
    cap->text = buf;
}
}  // namespace

TEST_CASE("logDispatch forwards level/tag/formatted args to the callback") {
    // svt_log.c:151-160: the forwarder hands ctx/level/tag/fmt/args to the
    // callback. Every printed level enumerated (range rule).
    LogCapture cap{};
    cap.level = l14_utility::SVT_AV1_LOG_FATAL;
    const l14_utility::SvtAv1LogLevel levels[] = {
        l14_utility::SVT_AV1_LOG_FATAL, l14_utility::SVT_AV1_LOG_ERROR, l14_utility::SVT_AV1_LOG_WARN,
        l14_utility::SVT_AV1_LOG_INFO,  l14_utility::SVT_AV1_LOG_DEBUG};
    for (l14_utility::SvtAv1LogLevel level : levels) {
        cap.called = false;
        cap.text.clear();
        l14_utility::logDispatch(captureCb, &cap, level, "tagX", "val=%d", 42);
        CHECK(cap.called);
        CHECK(cap.level == level);
        CHECK(cap.tag == "tagX");
        CHECK(cap.text == "val=42");
    }
}

TEST_CASE("logDispatch null-callback guard leaves the next dispatch intact") {
    // The reference's null-logger guard (svt_log.c:153-155) returns without
    // dispatching; the port's null-fn guard mirrors it. A missing guard
    // crashes the binary (the null call); the post-state check proves the
    // process survived and the next dispatch still forwards.
    LogCapture cap{};
    cap.called = true;
    l14_utility::logDispatch(nullptr, &cap, l14_utility::SVT_AV1_LOG_INFO, "t", "ignored");
    CHECK(cap.called);  // the guard did not touch the context
    l14_utility::logDispatch(captureCb, &cap, l14_utility::SVT_AV1_LOG_WARN, "t2", "v=%d", 7);
    CHECK(cap.called);
    CHECK(cap.level == l14_utility::SVT_AV1_LOG_WARN);
    CHECK(cap.text == "v=7");
}
