// fsr3_error_handling_test.cpp
// Unit tests for FSR3 error handling utility functions.
// Tests getFfxErrorDescription for all FfxErrorCode values, isRecoverableError
// classification, and getRecoveryAction strings.
//
// Pure-logic: no JNI, no Vulkan, no GL, no FidelityFX SDK runtime deps.
// Forward-declares the FfxErrorCode enum and helper functions to avoid pulling
// in fsr3_error_handling.h (which would bring vulkan.h, ffx_error.h, fsr_log.h,
// and many other runtime headers). The actual implementation is provided by
// fsr3_error_handling_test_impl.cpp -- a lightweight standalone copy of the
// production error handling functions.

#include <gtest/gtest.h>
#include <cstdint>

// ============================================================================
// Forward declarations -- types and functions under test
// ============================================================================
namespace fsr3 {
namespace error {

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

const char* getFfxErrorDescription(FfxErrorCode code);
bool isRecoverableError(FfxErrorCode code);
const char* getRecoveryAction(FfxErrorCode code);

}  // namespace error
}  // namespace fsr3

namespace {

using Code = fsr3::error::FfxErrorCode;

// ============================================================================
// getFfxErrorDescription
// ============================================================================

class GetFfxErrorDescriptionTest : public ::testing::Test {};

TEST_F(GetFfxErrorDescriptionTest, FFX_OK) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_OK),
                 "Operation completed successfully");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INVALID_POINTER) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_POINTER),
                 "A null or invalid pointer was provided");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INVALID_ALIGNMENT) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ALIGNMENT),
                 "An alignment requirement was not met");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INVALID_SIZE) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_SIZE),
                 "An invalid size parameter was provided");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INVALID_PATH) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_PATH),
                 "The specified file path is invalid");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_EOF) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_EOF),
                 "End of file reached unexpectedly");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_MALFORMED_DATA) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_MALFORMED_DATA),
                 "The input data is malformed or corrupted");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_OUT_OF_MEMORY) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_OUT_OF_MEMORY),
                 "Memory allocation failed");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INCOMPLETE_INTERFACE) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INCOMPLETE_INTERFACE),
                 "The interface is not fully implemented");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INVALID_ENUM) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ENUM),
                 "An invalid enum value was provided");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INVALID_ARGUMENT) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ARGUMENT),
                 "An invalid argument was provided");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_OUT_OF_RANGE) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_OUT_OF_RANGE),
                 "A value is out of the acceptable range");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_NULL_DEVICE) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_NULL_DEVICE),
                 "The device handle is null");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_BACKEND_API_ERROR) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_BACKEND_API_ERROR),
                 "The backend API returned an error");
}

TEST_F(GetFfxErrorDescriptionTest, FFX_ERROR_INSUFFICIENT_MEMORY) {
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INSUFFICIENT_MEMORY),
                 "Insufficient memory to complete the operation");
}

TEST_F(GetFfxErrorDescriptionTest, UnknownCodeReturnsDefault) {
    // Cast a value not in the enum to test the default branch
    auto unknown = static_cast<Code>(0x8000000f);
    EXPECT_STREQ(fsr3::error::getFfxErrorDescription(unknown),
                 "Unknown error code");
}

TEST_F(GetFfxErrorDescriptionTest, AllDescriptionsAreNonEmpty) {
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_OK), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_POINTER), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ALIGNMENT), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_SIZE), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_PATH), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_EOF), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_MALFORMED_DATA), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_OUT_OF_MEMORY), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INCOMPLETE_INTERFACE), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ENUM), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ARGUMENT), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_OUT_OF_RANGE), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_NULL_DEVICE), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_BACKEND_API_ERROR), "");
    EXPECT_STRNE(fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INSUFFICIENT_MEMORY), "");
}

TEST_F(GetFfxErrorDescriptionTest, AllDescriptionsAreDistinct) {
    // Check that no two known codes return the same description
    const char* descriptions[] = {
        fsr3::error::getFfxErrorDescription(Code::FFX_OK),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_POINTER),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ALIGNMENT),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_SIZE),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_PATH),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_EOF),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_MALFORMED_DATA),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_OUT_OF_MEMORY),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INCOMPLETE_INTERFACE),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ENUM),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INVALID_ARGUMENT),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_OUT_OF_RANGE),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_NULL_DEVICE),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_BACKEND_API_ERROR),
        fsr3::error::getFfxErrorDescription(Code::FFX_ERROR_INSUFFICIENT_MEMORY),
    };
    const int count = sizeof(descriptions) / sizeof(descriptions[0]);
    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            EXPECT_STRNE(descriptions[i], descriptions[j])
                << "Descriptions for codes at indices " << i << " and " << j << " are identical";
        }
    }
}

// ============================================================================
// isRecoverableError
// ============================================================================

class IsRecoverableErrorTest : public ::testing::Test {};

TEST_F(IsRecoverableErrorTest, FFX_OK_IsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_OK));
}

TEST_F(IsRecoverableErrorTest, OutOfMemoryIsRecoverable) {
    EXPECT_TRUE(fsr3::error::isRecoverableError(Code::FFX_ERROR_OUT_OF_MEMORY));
}

TEST_F(IsRecoverableErrorTest, InsufficientMemoryIsRecoverable) {
    EXPECT_TRUE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INSUFFICIENT_MEMORY));
}

TEST_F(IsRecoverableErrorTest, InvalidPointerIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INVALID_POINTER));
}

TEST_F(IsRecoverableErrorTest, InvalidAlignmentIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INVALID_ALIGNMENT));
}

TEST_F(IsRecoverableErrorTest, InvalidSizeIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INVALID_SIZE));
}

TEST_F(IsRecoverableErrorTest, InvalidArgumentIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INVALID_ARGUMENT));
}

TEST_F(IsRecoverableErrorTest, NullDeviceIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_NULL_DEVICE));
}

TEST_F(IsRecoverableErrorTest, InvalidPathIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INVALID_PATH));
}

TEST_F(IsRecoverableErrorTest, EOF_IsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_EOF));
}

TEST_F(IsRecoverableErrorTest, MalformedDataIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_MALFORMED_DATA));
}

TEST_F(IsRecoverableErrorTest, IncompleteInterfaceIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INCOMPLETE_INTERFACE));
}

TEST_F(IsRecoverableErrorTest, InvalidEnumIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INVALID_ENUM));
}

TEST_F(IsRecoverableErrorTest, OutOfRangeIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_OUT_OF_RANGE));
}

TEST_F(IsRecoverableErrorTest, BackendApiErrorIsNotRecoverable) {
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_BACKEND_API_ERROR));
}

TEST_F(IsRecoverableErrorTest, UnknownCodeReturnsNotRecoverable) {
    auto unknown = static_cast<Code>(0x8000000f);
    EXPECT_FALSE(fsr3::error::isRecoverableError(unknown));
}

TEST_F(IsRecoverableErrorTest, OnlyMemoryErrorsAreRecoverable) {
    // Verify that the only recoverable codes are the two memory-related ones
    // Collect all codes that claim to be recoverable
    struct { Code code; const char* name; } allCodes[] = {
        {Code::FFX_OK, "FFX_OK"},
        {Code::FFX_ERROR_INVALID_POINTER, "FFX_ERROR_INVALID_POINTER"},
        {Code::FFX_ERROR_INVALID_ALIGNMENT, "FFX_ERROR_INVALID_ALIGNMENT"},
        {Code::FFX_ERROR_INVALID_SIZE, "FFX_ERROR_INVALID_SIZE"},
        {Code::FFX_ERROR_INVALID_PATH, "FFX_ERROR_INVALID_PATH"},
        {Code::FFX_ERROR_EOF, "FFX_ERROR_EOF"},
        {Code::FFX_ERROR_MALFORMED_DATA, "FFX_ERROR_MALFORMED_DATA"},
        {Code::FFX_ERROR_OUT_OF_MEMORY, "FFX_ERROR_OUT_OF_MEMORY"},
        {Code::FFX_ERROR_INCOMPLETE_INTERFACE, "FFX_ERROR_INCOMPLETE_INTERFACE"},
        {Code::FFX_ERROR_INVALID_ENUM, "FFX_ERROR_INVALID_ENUM"},
        {Code::FFX_ERROR_INVALID_ARGUMENT, "FFX_ERROR_INVALID_ARGUMENT"},
        {Code::FFX_ERROR_OUT_OF_RANGE, "FFX_ERROR_OUT_OF_RANGE"},
        {Code::FFX_ERROR_NULL_DEVICE, "FFX_ERROR_NULL_DEVICE"},
        {Code::FFX_ERROR_BACKEND_API_ERROR, "FFX_ERROR_BACKEND_API_ERROR"},
        {Code::FFX_ERROR_INSUFFICIENT_MEMORY, "FFX_ERROR_INSUFFICIENT_MEMORY"},
    };
    for (const auto& entry : allCodes) {
        bool isRecoverable = fsr3::error::isRecoverableError(entry.code);
        bool expectedMemoryError =
            entry.code == Code::FFX_ERROR_OUT_OF_MEMORY ||
            entry.code == Code::FFX_ERROR_INSUFFICIENT_MEMORY;
        EXPECT_EQ(isRecoverable, expectedMemoryError)
            << entry.name << " recoverability mismatch";
    }
}

// ============================================================================
// getRecoveryAction
// ============================================================================

class GetRecoveryActionTest : public ::testing::Test {};

TEST_F(GetRecoveryActionTest, FFX_OK_DefaultAction) {
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_OK),
                 "Check input parameters and try again");
}

TEST_F(GetRecoveryActionTest, OutOfMemoryAction) {
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_OUT_OF_MEMORY),
                 "Reduce resolution or quality settings, then retry");
}

TEST_F(GetRecoveryActionTest, InsufficientMemoryAction) {
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INSUFFICIENT_MEMORY),
                 "Reduce resolution or quality settings, then retry");
}

TEST_F(GetRecoveryActionTest, IncompleteInterfaceAction) {
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INCOMPLETE_INTERFACE),
                 "Ensure all required interface methods are implemented");
}

TEST_F(GetRecoveryActionTest, BackendApiErrorAction) {
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_BACKEND_API_ERROR),
                 "Check GPU driver version and Vulkan SDK installation");
}

TEST_F(GetRecoveryActionTest, NullDeviceAction) {
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_NULL_DEVICE),
                 "Verify GPU is available and Vulkan device is initialized");
}

TEST_F(GetRecoveryActionTest, DefaultActionForOtherErrors) {
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INVALID_POINTER),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INVALID_ALIGNMENT),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INVALID_SIZE),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INVALID_PATH),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_EOF),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_MALFORMED_DATA),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INVALID_ENUM),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INVALID_ARGUMENT),
                 "Check input parameters and try again");
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_OUT_OF_RANGE),
                 "Check input parameters and try again");
}

TEST_F(GetRecoveryActionTest, UnknownCodeDefaultAction) {
    auto unknown = static_cast<Code>(0x8000000f);
    EXPECT_STREQ(fsr3::error::getRecoveryAction(unknown),
                 "Check input parameters and try again");
}

TEST_F(GetRecoveryActionTest, AllActionsAreNonEmpty) {
    EXPECT_STRNE(fsr3::error::getRecoveryAction(Code::FFX_OK), "");
    EXPECT_STRNE(fsr3::error::getRecoveryAction(Code::FFX_ERROR_OUT_OF_MEMORY), "");
    EXPECT_STRNE(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INSUFFICIENT_MEMORY), "");
    EXPECT_STRNE(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INCOMPLETE_INTERFACE), "");
    EXPECT_STRNE(fsr3::error::getRecoveryAction(Code::FFX_ERROR_BACKEND_API_ERROR), "");
    EXPECT_STRNE(fsr3::error::getRecoveryAction(Code::FFX_ERROR_NULL_DEVICE), "");
    EXPECT_STRNE(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INVALID_POINTER), "");
}

// ============================================================================
// Combined: consistency between description, recoverability, and action
// ============================================================================

class ErrorHandlingConsistencyTest : public ::testing::Test {};

TEST_F(ErrorHandlingConsistencyTest, MemoryErrorsHaveConsistentRecovery) {
    // Memory-related errors should be recoverable AND have a memory-specific action
    EXPECT_TRUE(fsr3::error::isRecoverableError(Code::FFX_ERROR_OUT_OF_MEMORY));
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_OUT_OF_MEMORY),
                 "Reduce resolution or quality settings, then retry");

    EXPECT_TRUE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INSUFFICIENT_MEMORY));
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INSUFFICIENT_MEMORY),
                 "Reduce resolution or quality settings, then retry");
}

TEST_F(ErrorHandlingConsistencyTest, NonRecoverableErrorsUseDefaultAction) {
    // Non-recoverable programming errors should all use the default action
    // EXCEPT for the explicitly handled ones (INCOMPLETE_INTERFACE, BACKEND_API_ERROR, NULL_DEVICE)
    Code nonRecoverableCodes[] = {
        Code::FFX_OK,
        Code::FFX_ERROR_INVALID_POINTER,
        Code::FFX_ERROR_INVALID_ALIGNMENT,
        Code::FFX_ERROR_INVALID_SIZE,
        Code::FFX_ERROR_INVALID_PATH,
        Code::FFX_ERROR_EOF,
        Code::FFX_ERROR_MALFORMED_DATA,
        Code::FFX_ERROR_INVALID_ENUM,
        Code::FFX_ERROR_INVALID_ARGUMENT,
        Code::FFX_ERROR_OUT_OF_RANGE,
    };
    for (Code code : nonRecoverableCodes) {
        EXPECT_FALSE(fsr3::error::isRecoverableError(code));
        EXPECT_STREQ(fsr3::error::getRecoveryAction(code),
                     "Check input parameters and try again");
    }
}

TEST_F(ErrorHandlingConsistencyTest, ExplicitActionCodesAreNotRecoverable) {
    // INCOMPLETE_INTERFACE, BACKEND_API_ERROR, and NULL_DEVICE each have a
    // custom recovery action but are NOT classified as recoverable
    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_INCOMPLETE_INTERFACE));
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_INCOMPLETE_INTERFACE),
                 "Ensure all required interface methods are implemented");

    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_BACKEND_API_ERROR));
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_BACKEND_API_ERROR),
                 "Check GPU driver version and Vulkan SDK installation");

    EXPECT_FALSE(fsr3::error::isRecoverableError(Code::FFX_ERROR_NULL_DEVICE));
    EXPECT_STREQ(fsr3::error::getRecoveryAction(Code::FFX_ERROR_NULL_DEVICE),
                 "Verify GPU is available and Vulkan device is initialized");
}

}  // namespace