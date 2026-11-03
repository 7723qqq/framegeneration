// fsr3_error_handling_test_impl.cpp
// Lightweight standalone reimplementation of FSR3 error handling functions
// for unit testing. Pure logic: no JNI, no Vulkan, no GL, no FidelityFX SDK deps.
// Defines its own FfxErrorCode enum so tests can run without ffx_error.h.
// Must be kept in sync with the production functions in fsr3_error_handling.cpp.

#include <cstdint>

namespace fsr3 {
namespace error {

// ============================================================================
// Local FfxErrorCode enum (standalone copy matching FidelityFX SDK ffx_error.h)
// ============================================================================

enum class FfxErrorCode : uint32_t {
    FFX_OK = 0,
    FFX_ERROR_INVALID_POINTER = 0x80000000,
    FFX_ERROR_INVALID_ALIGNMENT = 0x80000001,
    FFX_ERROR_INVALID_SIZE = 0x80000002,
    FFX_ERROR_INVALID_PATH = 0x80000004,
    FFX_ERROR_EOF = 0x80000005,
    FFX_ERROR_MALFORMED_DATA = 0x80000006,
    FFX_ERROR_OUT_OF_MEMORY = 0x80000007,
    FFX_ERROR_INCOMPLETE_INTERFACE = 0x80000008,
    FFX_ERROR_INVALID_ENUM = 0x80000009,
    FFX_ERROR_INVALID_ARGUMENT = 0x8000000a,
    FFX_ERROR_OUT_OF_RANGE = 0x8000000b,
    FFX_ERROR_NULL_DEVICE = 0x8000000c,
    FFX_ERROR_BACKEND_API_ERROR = 0x8000000d,
    FFX_ERROR_INSUFFICIENT_MEMORY = 0x8000000e,
};

// ============================================================================
// getFfxErrorDescription - identical to production fsr3_error_handling.cpp
// ============================================================================

const char* getFfxErrorDescription(FfxErrorCode code) {
    switch (code) {
        case FfxErrorCode::FFX_OK:                        return "Operation completed successfully";
        case FfxErrorCode::FFX_ERROR_INVALID_POINTER:     return "A null or invalid pointer was provided";
        case FfxErrorCode::FFX_ERROR_INVALID_ALIGNMENT:   return "An alignment requirement was not met";
        case FfxErrorCode::FFX_ERROR_INVALID_SIZE:        return "An invalid size parameter was provided";
        case FfxErrorCode::FFX_ERROR_INVALID_PATH:        return "The specified file path is invalid";
        case FfxErrorCode::FFX_ERROR_EOF:                 return "End of file reached unexpectedly";
        case FfxErrorCode::FFX_ERROR_MALFORMED_DATA:      return "The input data is malformed or corrupted";
        case FfxErrorCode::FFX_ERROR_OUT_OF_MEMORY:       return "Memory allocation failed";
        case FfxErrorCode::FFX_ERROR_INCOMPLETE_INTERFACE:return "The interface is not fully implemented";
        case FfxErrorCode::FFX_ERROR_INVALID_ENUM:        return "An invalid enum value was provided";
        case FfxErrorCode::FFX_ERROR_INVALID_ARGUMENT:    return "An invalid argument was provided";
        case FfxErrorCode::FFX_ERROR_OUT_OF_RANGE:        return "A value is out of the acceptable range";
        case FfxErrorCode::FFX_ERROR_NULL_DEVICE:         return "The device handle is null";
        case FfxErrorCode::FFX_ERROR_BACKEND_API_ERROR:   return "The backend API returned an error";
        case FfxErrorCode::FFX_ERROR_INSUFFICIENT_MEMORY: return "Insufficient memory to complete the operation";
        default:                                           return "Unknown error code";
    }
}

// ============================================================================
// isRecoverableError - identical to production fsr3_error_handling.cpp
// ============================================================================

bool isRecoverableError(FfxErrorCode code) {
    switch (code) {
        case FfxErrorCode::FFX_ERROR_OUT_OF_MEMORY:
        case FfxErrorCode::FFX_ERROR_INSUFFICIENT_MEMORY:
            return true; // May recover after resource cleanup
        case FfxErrorCode::FFX_ERROR_INVALID_POINTER:
        case FfxErrorCode::FFX_ERROR_INVALID_ALIGNMENT:
        case FfxErrorCode::FFX_ERROR_INVALID_SIZE:
        case FfxErrorCode::FFX_ERROR_INVALID_ARGUMENT:
        case FfxErrorCode::FFX_ERROR_NULL_DEVICE:
            return false; // Programming errors, not recoverable
        default:
            return false;
    }
}

// ============================================================================
// getRecoveryAction - identical to production fsr3_error_handling.cpp
// ============================================================================

const char* getRecoveryAction(FfxErrorCode code) {
    switch (code) {
        case FfxErrorCode::FFX_ERROR_OUT_OF_MEMORY:
        case FfxErrorCode::FFX_ERROR_INSUFFICIENT_MEMORY:
            return "Reduce resolution or quality settings, then retry";
        case FfxErrorCode::FFX_ERROR_INCOMPLETE_INTERFACE:
            return "Ensure all required interface methods are implemented";
        case FfxErrorCode::FFX_ERROR_BACKEND_API_ERROR:
            return "Check GPU driver version and Vulkan SDK installation";
        case FfxErrorCode::FFX_ERROR_NULL_DEVICE:
            return "Verify GPU is available and Vulkan device is initialized";
        default:
            return "Check input parameters and try again";
    }
}

} // namespace error
} // namespace fsr3