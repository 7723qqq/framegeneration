/**
 * @file vulkan_error_check.h
 * @brief DEPRECATED - This file is kept for backward compatibility only.
 *
 * All Vulkan error checking macros are now unified in vulkan_errors.h.
 * Please use the following explicitly named macros instead:
 *
 *   VK_CHECK_THROW(call)       - throws std::runtime_error on failure
 *   VK_CHECK_RETURN(call)      - returns false on failure
 *   VK_CHECK_RETURN_VAL(call, v) - returns v on failure
 *   VK_CHECK_LOG(call)         - logs error, continues execution
 *
 * For backward compatibility, the old macros are still available below,
 * but they now delegate to the unified versions from vulkan_errors.h.
 */

#pragma once

#include "vulkan_errors.h"

// ============================================================
// Backward Compatibility - Deprecated Macros
// ============================================================

// VK_CHECK_RESULT is now an alias for VK_CHECK_RETURN_VAL
// (was: VK_CHECK_RESULT(call, retVal, logger))
// Note: The logger parameter is ignored; unified logging is used instead.
#ifdef VK_CHECK_RESULT
#undef VK_CHECK_RESULT
#endif
#define VK_CHECK_RESULT(call, retVal, logger) VK_CHECK_RETURN_VAL(call, retVal)

// VK_CHECK_NO_RET is now an alias for VK_CHECK_LOG
#ifdef VK_CHECK_NO_RET
#undef VK_CHECK_NO_RET
#endif
#define VK_CHECK_NO_RET(call) VK_CHECK_LOG(call)

// VK_CHECK_LOG_OLD (2-param version with logger) maps to unified VK_CHECK_LOG
#ifdef VK_CHECK_LOG_OLD
#undef VK_CHECK_LOG_OLD
#endif
#define VK_CHECK_LOG_OLD(call, logger) VK_CHECK_LOG(call)

// VulkanResult struct is preserved for backward compatibility
struct VulkanResult {
    VkResult code;
    bool success;
    
    VulkanResult(VkResult r) : code(r), success(r == VK_SUCCESS) {}
    
    operator bool() const { return success; }
    operator VkResult() const { return code; }
    
    static const char* ToString(VkResult result) {
        return vkResultToString(result);
    }
};

inline void LogVulkanResult(const char* context, VkResult result) {
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("%s: %s (%d)", context, vkResultToString(result), static_cast<int>(result));
    }
}
