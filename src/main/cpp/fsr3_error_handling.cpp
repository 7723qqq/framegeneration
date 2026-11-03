/**
 * @file fsr3_error_handling.cpp
 * @brief FSR3 Error Handling Implementation
 *
 * This file provides the implementation for error handling utilities
 * that were previously only available as inline functions in the header.
 *
 * For logging, use #include "fsr_log.h"
 * For Vulkan error codes, use #include "vulkan_errors.h"
 * For backward-compatible macros, use #include "fsr3_error_handling.h"
 */

#include "fsr3_error_handling.h"
#include "fsr_log.h"

namespace fsr3 {
namespace error {

/**
 * @brief Get a human-readable description for a FidelityFX error code
 * @param code FfxErrorCode to describe
 * @return Human-readable description string
 */
const char* getFfxErrorDescription(FfxErrorCode code) {
    switch (code) {
        case FFX_OK:                        return "Operation completed successfully";
        case FFX_ERROR_INVALID_POINTER:     return "A null or invalid pointer was provided";
        case FFX_ERROR_INVALID_ALIGNMENT:   return "An alignment requirement was not met";
        case FFX_ERROR_INVALID_SIZE:        return "An invalid size parameter was provided";
        case FFX_ERROR_INVALID_PATH:        return "The specified file path is invalid";
        case FFX_ERROR_EOF:                 return "End of file reached unexpectedly";
        case FFX_ERROR_MALFORMED_DATA:      return "The input data is malformed or corrupted";
        case FFX_ERROR_OUT_OF_MEMORY:       return "Memory allocation failed";
        case FFX_ERROR_INCOMPLETE_INTERFACE:return "The interface is not fully implemented";
        case FFX_ERROR_INVALID_ENUM:        return "An invalid enum value was provided";
        case FFX_ERROR_INVALID_ARGUMENT:    return "An invalid argument was provided";
        case FFX_ERROR_OUT_OF_RANGE:        return "A value is out of the acceptable range";
        case FFX_ERROR_NULL_DEVICE:         return "The device handle is null";
        case FFX_ERROR_BACKEND_API_ERROR:   return "The backend API returned an error";
        case FFX_ERROR_INSUFFICIENT_MEMORY: return "Insufficient memory to complete the operation";
        default:                            return "Unknown error code";
    }
}

/**
 * @brief Check if an FfxErrorCode represents a recoverable error
 * @param code FfxErrorCode to check
 * @return true if the error may be recoverable
 */
bool isRecoverableError(FfxErrorCode code) {
    switch (code) {
        case FFX_ERROR_OUT_OF_MEMORY:
        case FFX_ERROR_INSUFFICIENT_MEMORY:
            return true; // May recover after resource cleanup
        case FFX_ERROR_INVALID_POINTER:
        case FFX_ERROR_INVALID_ALIGNMENT:
        case FFX_ERROR_INVALID_SIZE:
        case FFX_ERROR_INVALID_ARGUMENT:
        case FFX_ERROR_NULL_DEVICE:
            return false; // Programming errors, not recoverable
        default:
            return false;
    }
}

/**
 * @brief Get recommended recovery action for an FfxErrorCode
 * @param code FfxErrorCode to get action for
 * @return Suggested action string
 */
const char* getRecoveryAction(FfxErrorCode code) {
    switch (code) {
        case FFX_ERROR_OUT_OF_MEMORY:
        case FFX_ERROR_INSUFFICIENT_MEMORY:
            return "Reduce resolution or quality settings, then retry";
        case FFX_ERROR_INCOMPLETE_INTERFACE:
            return "Ensure all required interface methods are implemented";
        case FFX_ERROR_BACKEND_API_ERROR:
            return "Check GPU driver version and Vulkan SDK installation";
        case FFX_ERROR_NULL_DEVICE:
            return "Verify GPU is available and Vulkan device is initialized";
        default:
            return "Check input parameters and try again";
    }
}

} // namespace error
} // namespace fsr3
