/**
 * @file fsr3_error_handling.h
 * @brief FSR3 Error Handling and Logging Utilities
 *
 * DEPRECATED: This file is kept for backward compatibility.
 * Please use "fsr_log.h" for logging and "vulkan_errors.h" for error codes.
 *
 * This file now includes the unified logging system and re-exports
 * all macros for backward compatibility.
 */

// Must undef constants BEFORE any includes - Windows SDK defines it as a macro
#ifdef constants
#undef constants
#endif

#ifndef FSR3_ERROR_HANDLING_H
#define FSR3_ERROR_HANDLING_H

// Prevent Windows macros interference
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

// Include vulkan first to avoid constants macro conflict
#include <vulkan/vulkan.h>
#include <FidelityFX/host/ffx_error.h>

// Undef constants again after vulkan.h
#ifdef constants
#undef constants
#endif

// Include the unified logging system
#include "fsr_log.h"

// Include the unified Vulkan error codes
#include "vulkan_errors.h"

#include <stdexcept>
#include <sstream>
#include <cstdarg>

namespace fsr3 {
namespace logging {

/**
 * @brief Log level enum (DEPRECATED, use fsr::log::Level)
 */
enum class Fsr3LogLevel : int {
    FSR3_LOG_DEBUG = 0,
    FSR3_LOG_INFO = 1,
    FSR3_LOG_WARN = 2,
    FSR3_LOG_ERROR = 3
};

} // namespace logging
} // namespace fsr3

// Backward compatibility alias
using Fsr3LogLevel = fsr3::logging::Fsr3LogLevel;

// ============================================================
// Backward Compatibility Layer
// All these macros now delegate to the unified fsr_log.h
// ============================================================

/**
 * @deprecated Use FSR_LOG_INFO instead
 */
#ifndef FSR3_LOG_INFO
#define FSR3_LOG_INFO(...) FSR_LOG_INFO(__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_WARN instead
 */
#ifndef FSR3_LOG_WARN
#define FSR3_LOG_WARN(...) FSR_LOG_WARN(__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_ERROR instead
 */
#ifndef FSR3_LOG_ERROR
#define FSR3_LOG_ERROR(...) FSR_LOG_ERROR(__VA_ARGS__)
#endif

/**
 * @deprecated Use FSR_LOG_DEBUG instead
 */
#ifndef LOG_DEBUG
#define LOG_DEBUG(msg) FSR_LOG_DEBUG("%s", msg)
#endif

/**
 * @deprecated Use FSR_LOG_INFO instead
 */
#ifndef LOG_INFO
#define LOG_INFO(msg) FSR_LOG_INFO("%s", msg)
#endif

/**
 * @deprecated Use FSR_LOG_WARN instead
 */
#ifndef LOG_WARN
#define LOG_WARN(msg) FSR_LOG_WARN("%s", msg)
#endif

/**
 * @deprecated Use FSR_LOG_ERROR instead
 */
#ifndef LOG_ERROR
#define LOG_ERROR(msg) FSR_LOG_ERROR("%s", msg)
#endif

// Format string versions for backward compatibility
#define FSR3_LOG_DEBUG_FMT(fmt, ...) FSR_LOG_DEBUG(fmt, ##__VA_ARGS__)
#define FSR3_LOG_INFO_FMT(fmt, ...)  FSR_LOG_INFO(fmt, ##__VA_ARGS__)
#define FSR3_LOG_WARN_FMT(fmt, ...)  FSR_LOG_WARN(fmt, ##__VA_ARGS__)
#define FSR3_LOG_ERROR_FMT(fmt, ...) FSR_LOG_ERROR(fmt, ##__VA_ARGS__)

// ============================================================
// Error Check Macros
// ============================================================
//
// VK_CHECK is now defined in vulkan_errors.h as VK_CHECK_THROW.
// This header includes vulkan_errors.h, so VK_CHECK is available.
//
// For different behaviors, use the explicitly named macros:
//   VK_CHECK_THROW(call)    - throws std::runtime_error on failure
//   VK_CHECK_RETURN(call)   - returns false on failure
//   VK_CHECK_RETURN_VAL(call, val) - returns val on failure
//   VK_CHECK_LOG(call)      - logs error, continues execution
//   BRIDGE_VK_CHECK(call)   - returns false on failure (JNI bridge style)
//

// VK_CHECK is already defined by vulkan_errors.h (included above).
// If it wasn't defined (shouldn't happen), provide a fallback.
#ifndef VK_CHECK
#define VK_CHECK(result) \
    do { \
        VkResult res = (result); \
        if (res != VK_SUCCESS) { \
            FSR_LOG_ERROR("Vulkan error at %s:%d: %s (0x%x)", \
                __FILE__, __LINE__, vkResultToString(res), res); \
            throw std::runtime_error("Vulkan error: " + std::string(vkResultToString(res))); \
        } \
    } while(0)
#endif

// VK_CHECK_LOG is already defined by vulkan_errors.h.
// If it wasn't defined (shouldn't happen), provide a fallback.
#ifndef VK_CHECK_LOG
#define VK_CHECK_LOG(result) \
    do { \
        VkResult res = (result); \
        if (res != VK_SUCCESS) { \
            FSR_LOG_ERROR("Vulkan error at %s:%d: %s (0x%x)", \
                __FILE__, __LINE__, vkResultToString(res), res); \
        } \
    } while(0)
#endif

/**
 * @brief JNI environment exception check with early return
 * @param env JNI environment pointer
 */
#define JNI_CHECK(env) \
    do { \
        if ((env)->ExceptionCheck()) { \
            (env)->ExceptionDescribe(); \
            (env)->ExceptionClear(); \
            FSR_LOG_ERROR("JNI exception at %s:%d", __FILE__, __LINE__); \
            return; \
        } \
    } while(0)

/**
 * @brief JNI environment exception check with return value
 * @param env JNI environment pointer
 * @param ret Value to return on exception
 */
#define JNI_CHECK_RET(env, ret) \
    do { \
        if ((env)->ExceptionCheck()) { \
            (env)->ExceptionDescribe(); \
            (env)->ExceptionClear(); \
            FSR_LOG_ERROR("JNI exception at %s:%d", __FILE__, __LINE__); \
            return (ret); \
        } \
    } while(0)

/**
 * @brief FidelityFX error code check with exception throw
 * @param result FfxErrorCode to check
 * @throws std::runtime_error if result is not FFX_OK
 */
#define FFX_CHECK(result) \
    do { \
        FfxErrorCode res = (result); \
        if (res != FFX_OK) { \
            FSR_LOG_ERROR("FSR3 SDK error at %s:%d: %s (%d)", \
                __FILE__, __LINE__, ffxErrorCodeToString(res), res); \
            throw std::runtime_error("FSR3 SDK error: " + std::string(ffxErrorCodeToString(res))); \
        } \
    } while(0)

// ============================================================
// Error Code to String Functions
// ============================================================

/**
 * @brief Convert FfxErrorCode to string (DEPRECATED, use vulkan_errors.h)
 */
inline const char* ffxErrorCodeToString(FfxErrorCode result) {
    switch (result) {
        case FFX_OK: return "FFX_OK";
        case FFX_ERROR_INVALID_POINTER: return "FFX_ERROR_INVALID_POINTER";
        case FFX_ERROR_INVALID_ALIGNMENT: return "FFX_ERROR_INVALID_ALIGNMENT";
        case FFX_ERROR_INVALID_SIZE: return "FFX_ERROR_INVALID_SIZE";
        case FFX_ERROR_INVALID_PATH: return "FFX_ERROR_INVALID_PATH";
        case FFX_ERROR_EOF: return "FFX_ERROR_EOF";
        case FFX_ERROR_MALFORMED_DATA: return "FFX_ERROR_MALFORMED_DATA";
        case FFX_ERROR_OUT_OF_MEMORY: return "FFX_ERROR_OUT_OF_MEMORY";
        case FFX_ERROR_INCOMPLETE_INTERFACE: return "FFX_ERROR_INCOMPLETE_INTERFACE";
        case FFX_ERROR_INVALID_ENUM: return "FFX_ERROR_INVALID_ENUM";
        case FFX_ERROR_INVALID_ARGUMENT: return "FFX_ERROR_INVALID_ARGUMENT";
        case FFX_ERROR_OUT_OF_RANGE: return "FFX_ERROR_OUT_OF_RANGE";
        case FFX_ERROR_NULL_DEVICE: return "FFX_ERROR_NULL_DEVICE";
        case FFX_ERROR_BACKEND_API_ERROR: return "FFX_ERROR_BACKEND_API_ERROR";
        case FFX_ERROR_INSUFFICIENT_MEMORY: return "FFX_ERROR_INSUFFICIENT_MEMORY";
        default: return "UNKNOWN_FFX_ERROR";
    }
}

/**
 * @brief Convert Fsr3LogLevel to string (DEPRECATED)
 */

// Undef Windows SDK 'constants' macro after all includes
// Windows SDK defines this macro which conflicts with fsr3::constants namespace usage
#ifdef constants
#undef constants
#endif

#endif // FSR3_ERROR_HANDLING_H
