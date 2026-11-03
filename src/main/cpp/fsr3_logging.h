/**
 * @file fsr3_logging.h
 * @brief FSR3 Logging System (DEPRECATED)
 *
 * DEPRECATED: This file is kept for backward compatibility only.
 * Please use "fsr_log.h" for all new code.
 *
 * This file now includes the unified logging system and re-exports
 * all macros for backward compatibility.
 */

#pragma once

// Include the unified logging system
#include "fsr_log.h"

#include <cstdio>
#include <cstdarg>
#include <exception>

#ifdef ERROR
#undef ERROR
#endif

namespace FSR3 {

/**
 * @brief Log level enum (DEPRECATED, use fsr::log::Level)
 */
enum class LogLevel {
    DEBUG = 0,
    INFO = 1,
    WARN = 2,
    ERROR_LEVEL = 3,
    FATAL = 4
};

// Backward compatibility for namespace-level variables
inline LogLevel g_currentLogLevel = LogLevel::INFO;
inline const char* g_logModuleName = "FSR3";

/**
 * @brief Set minimum log level (backward compatibility)
 */
inline void SetLogLevel(LogLevel level) {
    fsr::log::setMinLevel(static_cast<fsr::log::Level>(static_cast<int>(level)));
}

/**
 * @brief Set module name (backward compatibility)
 */
inline void SetLogModuleName(const char* name) {
    fsr::log::setModuleName(name);
}

/**
 * @brief Internal log function (DEPRECATED)
 */
inline void LogInternal(LogLevel level, const char* file, int line, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fsr::log::logInternal(static_cast<fsr::log::Level>(static_cast<int>(level)), file, line, fmt, args);
    va_end(args);
}

} // namespace FSR3

// ============================================================
// Backward Compatibility Macros
// These now delegate to the unified fsr_log.h
// ============================================================

/**
 * @deprecated Use FSR_LOG_DEBUG instead
 */
#ifndef LOG_DEBUG
#define LOG_DEBUG(fmt, ...) FSR_LOG_DEBUG(fmt, ##__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_INFO instead
 */
#ifndef LOG_INFO
#define LOG_INFO(fmt, ...)  FSR_LOG_INFO(fmt, ##__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_WARN instead
 */
#ifndef LOG_WARN
#define LOG_WARN(fmt, ...)  FSR_LOG_WARN(fmt, ##__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_WARN instead
 */
#ifndef LOG_WARNING
#define LOG_WARNING(fmt, ...)  FSR_LOG_WARN(fmt, ##__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_ERROR instead
 */
#ifndef LOG_ERROR
#define LOG_ERROR(fmt, ...) FSR_LOG_ERROR(fmt, ##__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_FATAL instead
 */
#ifndef LOG_FATAL
#define LOG_FATAL(fmt, ...) FSR_LOG_FATAL(fmt, ##__VA_ARGS__)
#endif

// Conditional logging macros
#define LOG_IF_DEBUG(cond, fmt, ...) do { if (cond) FSR_LOG_DEBUG(fmt, ##__VA_ARGS__); } while(0)
#define LOG_IF_ERROR(cond, fmt, ...) do { if (cond) FSR_LOG_ERROR(fmt, ##__VA_ARGS__); } while(0)

// ZeroCopy logging compatibility macros
#define ZEROCOPY_LOG_DEBUG FSR_LOG_DEBUG
#define ZEROCOPY_LOG_INFO  FSR_LOG_INFO
#define ZEROCOPY_LOG_WARN  FSR_LOG_WARN
#define ZEROCOPY_LOG_ERROR FSR_LOG_ERROR
