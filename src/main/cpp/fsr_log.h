/**
 * @file fsr_log.h
 * @brief FSR Unified Logging System
 *
 * Unified logging system combining:
 * - fsr3_error_handling.h (FSR3_LOG_* macros)
 * - fsr3_logging.h (LOG_* macros)
 * - fsr_logger.h (LOGD/LOGI/LOGW/LOGE macros)
 *
 * Usage:
 *   #include "fsr_log.h"
 *   FSR_LOG_INFO("This is an info message: %d", value);
 *   FSR_LOG_ERROR("This is an error: %s", errorStr);
 *
 * Backward compatible macros:
 *   LOG_DEBUG, LOG_INFO, LOG_WARN, LOG_ERROR  (from fsr3_logging.h)
 *   FSR3_LOG_DEBUG, FSR3_LOG_INFO, FSR3_LOG_WARN, FSR3_LOG_ERROR  (from fsr3_error_handling.h)
 *   LOGD, LOGI, LOGW, LOGE  (from fsr_logger.h)
 *   ZEROCOPY_LOG_*  (from fsr3_logging.h)
 */

// Must undef constants BEFORE any includes - Windows SDK defines it as a macro
// This MUST be before any #ifndef guards
#ifdef constants
#undef constants
#endif

#ifndef FSR_LOG_H
#define FSR_LOG_H

// Prevent Windows macros interference
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef constants
#undef constants
#endif
#endif

#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <exception>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include <atomic>

#ifdef ERROR
#undef ERROR  // Windows headers may define ERROR macro
#endif

namespace fsr {
namespace log {

/**
 * @brief Log level enumeration
 */
enum class Level : int {
    DEBUG = 0,
    INFO = 1,
    WARN = 2,
    ERROR = 3,
    FATAL = 4
};

// Log level to string mapping
inline const char* levelToString(Level level) {
    switch (level) {
        case Level::DEBUG: return "DEBUG";
        case Level::INFO:  return "INFO";
        case Level::WARN:  return "WARN";
        case Level::ERROR: return "ERROR";
        case Level::FATAL: return "FATAL";
        default: return "UNKNOWN";
    }
}

// Level to short tag mapping
inline const char* levelToTag(Level level) {
    switch (level) {
        case Level::DEBUG: return "D";
        case Level::INFO:  return "I";
        case Level::WARN:  return "W";
        case Level::ERROR: return "E";
        case Level::FATAL: return "F";
        default: return "?";
    }
}

// Global log level control (default INFO)
inline Level g_minLevel = Level::INFO;

// Module name
inline const char* g_moduleName = "FSR";

/**
 * @brief Set minimum log level
 */
inline void setMinLevel(Level level) {
    g_minLevel = level;
}

/**
 * @brief Get minimum log level
 */
inline Level getMinLevel() {
    return g_minLevel;
}

/**
 * @brief Set module name
 */
inline void setModuleName(const char* name) {
    g_moduleName = name;
}

/**
 * @brief Core log output function
 */
inline void logInternal(Level level, const char* file, int line, const char* fmt, va_list args) {
    if (level < g_minLevel) return;

    // Output format: [MODULE][LEVEL] message (file:line)
    printf("[%s][%s] ", g_moduleName, levelToString(level));

    va_list argsCopy;
    va_copy(argsCopy, args);
    vprintf(fmt, argsCopy);
    va_end(argsCopy);

    // DEBUG level outputs file location
    if (level <= Level::DEBUG) {
        printf(" (%s:%d)", file, line);
    }

    printf("\n");

    // FATAL level terminates program
    if (level == Level::FATAL) {
        std::terminate();
    }
}

/**
 * @brief Log output function (variadic version)
 */
inline void logVa(Level level, const char* file, int line, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    logInternal(level, file, line, fmt, args);
    va_end(args);
}

/**
 * @brief Formatted string log (using va_list)
 */
inline void logFormattedVa(Level level, const char* file, int line,
                           const char* fmt, va_list args) {
    if (level < g_minLevel) return;

    printf("[%s][%s] ", g_moduleName, levelToString(level));

    va_list args_copy;
    va_copy(args_copy, args);
    int len = vsnprintf(nullptr, 0, fmt, args_copy);
    va_end(args_copy);

    if (len > 0) {
        std::vector<char> buffer(len + 1);
        vsnprintf(buffer.data(), buffer.size(), fmt, args);
        printf("%s", buffer.data());
    }

    if (level <= Level::DEBUG) {
        printf(" (%s:%d)", file, line);
    }

    printf("\n");

    if (level == Level::FATAL) {
        std::terminate();
    }
}

/**
 * @brief Convert a formatted-log argument to a form that is safe to pass to a
 * C variadic function. std::string is passed by value in the log macros, which
 * MSVC flags as non-portable (C4840); use its NUL-terminated buffer instead.
 */
inline const char* toVariadicArg(const std::string& value) {
    return value.c_str();
}

/** Non-const lvalues must also resolve to the const char* overload above. */
inline const char* toVariadicArg(std::string& value) {
    return value.c_str();
}

/** Rvalues stay alive until the end of the enclosing snprintf full-expression. */
inline const char* toVariadicArg(std::string&& value) {
    return value.c_str();
}

template<typename T>
inline std::enable_if_t<!std::is_same_v<std::decay_t<T>, std::string>, T&&>
toVariadicArg(T&& value) {
    return std::forward<T>(value);
}

/**
 * @brief Formatted string log
 */
template<typename... Args>
inline void logFormatted(Level level, const char* file, int line,
                          const char* fmt, Args&&... args) {
    if (level < g_minLevel) return;

    printf("[%s][%s] ", g_moduleName, levelToString(level));

    char buffer[4096];
    int len = snprintf(buffer, sizeof(buffer), fmt, toVariadicArg(std::forward<Args>(args))...);
    if (len > 0 && static_cast<size_t>(len) < sizeof(buffer)) {
        printf("%s", buffer);
    }

    if (level <= Level::DEBUG) {
        printf(" (%s:%d)", file, line);
    }

    printf("\n");

    if (level == Level::FATAL) {
        std::terminate();
    }
}

} // namespace log
} // namespace fsr

// ============================================
// Main log macros (recommended)
// ============================================

#define FSR_LOG_DEBUG(fmt, ...) \
    fsr::log::logFormatted(fsr::log::Level::DEBUG, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define FSR_LOG_INFO(fmt, ...) \
    fsr::log::logFormatted(fsr::log::Level::INFO, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define FSR_LOG_WARN(fmt, ...) \
    fsr::log::logFormatted(fsr::log::Level::WARN, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define FSR_LOG_ERROR(fmt, ...) \
    fsr::log::logFormatted(fsr::log::Level::ERROR, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define FSR_LOG_FATAL(fmt, ...) \
    fsr::log::logFormatted(fsr::log::Level::FATAL, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

// Conditional log macros
#define FSR_LOG_IF_DEBUG(cond, fmt, ...) \
    do { if (cond) FSR_LOG_DEBUG(fmt, ##__VA_ARGS__); } while(0)
#define FSR_LOG_IF_ERROR(cond, fmt, ...) \
    do { if (cond) FSR_LOG_ERROR(fmt, ##__VA_ARGS__); } while(0)

// Macros to set log level and module name
#define FSR_LOG_SET_LEVEL(level) fsr::log::setMinLevel(level)
#define FSR_LOG_SET_MODULE(name) fsr::log::setModuleName(name)

// ============================================
// Backward compatible macros (legacy systems)
// ============================================

// Compatible with fsr3_logging.h: LOG_DEBUG, LOG_INFO, LOG_WARN, LOG_ERROR
#define LOG_DEBUG FSR_LOG_DEBUG
#define LOG_INFO  FSR_LOG_INFO
#define LOG_WARN  FSR_LOG_WARN
#define LOG_WARNING FSR_LOG_WARN
#define LOG_ERROR  FSR_LOG_ERROR
#define LOG_FATAL  FSR_LOG_FATAL

// Compatible with fsr_logger.h: LOGD, LOGI, LOGW, LOGE
#ifndef LOGD
#define LOGD FSR_LOG_DEBUG
#endif
#ifndef LOGI
#define LOGI FSR_LOG_INFO
#endif
#ifndef LOGW
#define LOGW FSR_LOG_WARN
#endif
#ifndef LOGE
#define LOGE FSR_LOG_ERROR
#endif

// Compatible with fsr3_logging.h: ZEROCOPY_LOG_*
#define ZEROCOPY_LOG_DEBUG FSR_LOG_DEBUG
#define ZEROCOPY_LOG_INFO  FSR_LOG_INFO
#define ZEROCOPY_LOG_WARN  FSR_LOG_WARN
#define ZEROCOPY_LOG_ERROR FSR_LOG_ERROR

// Compatible with fsr3_error_handling.h: FSR3_LOG_*
#define FSR3_LOG_DEBUG FSR_LOG_DEBUG
#define FSR3_LOG_INFO  FSR_LOG_INFO
#define FSR3_LOG_WARN  FSR_LOG_WARN
#define FSR3_LOG_ERROR FSR_LOG_ERROR
#define FSR3_LOG_FATAL FSR_LOG_FATAL

// Compatible with async_layout_transition.cpp style
#define ASYNC_LOG_INFO  FSR_LOG_INFO
#define ASYNC_LOG_ERROR FSR_LOG_ERROR

// Undef Windows SDK 'constants' macro after all includes
// Windows SDK defines this macro which conflicts with fsr3::constants namespace usage
#ifdef constants
#undef constants
#endif

#endif // FSR_LOG_H
