// l14_utility - the svt_log pure surface (A13, LG1): the level->string
// predicate and the SvtAv1LogLevel mirror.
// Reference: third_party/SVT-AV1/Source/Lib/Codec/svt_log.c (.h).
// PARKED named (the OS logging shell): default_logger, the Logger/
// DefaultCtx globals, the once-routine init, logger_cleanup, the getenv
// ("SVT_LOG") parse and the FILE* sink (svt_log.c:40-:141); the SVT_LOG/
// SVT_DEBUG/... macro family (svt_log.h:24-:34) and the
// CONFIG_LOG_QUIET CALL_MACRO block (:39-:46).
#pragma once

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

}  // namespace l14_utility
