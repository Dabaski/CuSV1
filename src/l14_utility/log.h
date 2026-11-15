// l14_utility - the svt_log pure surface (A13, LG1): the level->string
// predicate and the SvtAv1LogLevel mirror.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/svt_log.c (.h).
// PARKED named (the OS logging shell): default_logger, the Logger/
// DefaultCtx globals, the once-routine init, logger_cleanup, the getenv
// ("SVT_LOG") parse and the FILE* sink (svt_log.c:40-:141); the SVT_LOG/
// SVT_DEBUG/... macro family (svt_log.h:24-:34) and the
// CONFIG_LOG_QUIET CALL_MACRO block (:39-:46).
#pragma once

#include <cstdarg>
#include <cstdint>

namespace l14_utility {

// SvtAv1LogLevel - the EbSvtAv1Enc.h:1074-:1081 API enum, mirrored (the
// l14 mirror precedent: the API header is out of the portable surface).
enum SvtAv1LogLevel {
    SVT_AV1_LOG_ALL   = -1,
    SVT_AV1_LOG_FATAL = 0,
    SVT_AV1_LOG_ERROR = 1,
    SVT_AV1_LOG_WARN  = 2,
    SVT_AV1_LOG_INFO  = 3,
    SVT_AV1_LOG_DEBUG = 4
};

// log_level_str - svt_log.c:23-:38 verbatim: the prefix string the
// default logger prints per level. The enum's five real levels map
// one-to-one; anything else falls to "unknown" (SVT_AV1_LOG_ALL = -1 is
// a filter level, not a printed one).
inline const char* logLevelStr(SvtAv1LogLevel level) {
    switch (level) {
    case SVT_AV1_LOG_FATAL: return "fatal";
    case SVT_AV1_LOG_ERROR: return "error";
    case SVT_AV1_LOG_WARN: return "warn";
    case SVT_AV1_LOG_INFO: return "info";
    case SVT_AV1_LOG_DEBUG: return "debug";
    default: return "unknown";
    }
}

// SvtAv1LogCallback - EbSvtAv1Enc.h:1094, the API typedef mirrored (the
// l14 mirror precedent: the API header is out of the portable surface).
typedef void (*SvtAv1LogCallback)(void* context, SvtAv1LogLevel level, const char* tag, const char* fmt,
                                  va_list args);

// The default_logger's level gate (svt_log.c:58-:60): print iff
// level <= logger->level. The DefaultCtx's FILE* sink (default_logger's
// fprintf/vfprintf/fflush, logger_cleanup, logger_create, get_logger,
// svt_aom_log, svt_aom_log_set_callback) is PARKED named (the OS logging
// shell).
constexpr bool defaultLoggerLevelGate(SvtAv1LogLevel level, SvtAv1LogLevel loggerLevel) {
    return level <= loggerLevel;
}

// The default_logger's tag prefix format string (svt_log.c:62).
constexpr const char* defaultLoggerTagPrefix = "%s[%s]: ";

// The SVT_LOG getenv parse range (svt_log.c:112-:114): the level must sit
// in [SVT_AV1_LOG_ALL, SVT_AV1_LOG_DEBUG]. The atoi/getenv parse is the
// OS shell.
constexpr bool isValidLogLevel(std::int32_t newLevel) {
    return newLevel >= SVT_AV1_LOG_ALL && newLevel <= SVT_AV1_LOG_DEBUG;
}

}  // namespace l14_utility
