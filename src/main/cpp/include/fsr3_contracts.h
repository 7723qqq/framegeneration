/**
 * @file fsr3_contracts.h
 * @brief Contract-based design macros for FrameGeneration project.
 *
 * Simulates C++20 Contracts ([[expects]], [[ensures]], [[invariant]])
 * which were deferred from the C++20 standard. These macros provide
 * compile-time and runtime enforcement of preconditions, postconditions,
 * and class invariants.
 *
 * Strategy:
 *   - Debug builds:   Hard assertions — violation triggers debug break + log
 *   - Release builds: Soft assertions — violation logs error but continues
 *                     (can be upgraded to hard via FSR3_CONTRACTS_STRICT)
 *   - FSR3_CONTRACTS_OFF: Completely disables all contract checks (zero overhead)
 *
 * Usage examples:
 *   FSR3_EXPECTS(ptr != nullptr);           // precondition at function entry
 *   FSR3_ENSURES(result >= 0);              // postcondition at function exit
 *   FSR3_INVARIANT(size_ >= 0);             // class invariant check
 *   FSR3_ASSERT(vkResult == VK_SUCCESS);    // general assertion
 *
 * @version 1.0
 * @date 2026-05-22
 */

#ifndef FSR3_CONTRACTS_H
#define FSR3_CONTRACTS_H

#include <cstdio>
#include <cstdlib>

#ifdef _MSC_VER
    #include <intrin.h>
#endif

// =============================================================================
// Configuration: Choose contract enforcement level
// =============================================================================

// FSR3_CONTRACTS_OFF    — Disable all contract checks (zero runtime overhead)
// FSR3_CONTRACTS_SOFT   — Log violations but continue execution (Release default)
// FSR3_CONTRACTS_STRICT — Hard break on violations (Debug default, or forced in Release)
// Default: STRICT in Debug, SOFT in Release

#if defined(FSR3_CONTRACTS_OFF)
    // All contract macros expand to nothing
    #define FSR3_EXPECTS(cond)
    #define FSR3_ENSURES(cond)
    #define FSR3_INVARIANT(cond)
    #define FSR3_ASSERT(cond)
    #define FSR3_EXPECTS_MSG(cond, msg)
    #define FSR3_ENSURES_MSG(cond, msg)
    #define FSR3_INVARIANT_MSG(cond, msg)
    #define FSR3_ASSERT_MSG(cond, msg)

#elif defined(FSR3_CONTRACTS_STRICT) || !defined(NDEBUG)
    // STRICT mode: Hard break on violation (Debug builds default to this)

    #define FSR3_CONTRACT_VIOLATION_HANDLER(cond, kind, file, line, func) \
        do { \
            fprintf(stderr, "\n[FSR3 CONTRACT VIOLATION] %s failed!\n" \
                    "  Condition: %s\n" \
                    "  Location:  %s:%d\n" \
                    "  Function:  %s\n\n", \
                    kind, cond, file, line, func); \
            fflush(stderr); \
            _fsr3_contract_debug_break(); \
        } while(0)

    #define FSR3_CONTRACT_VIOLATION_HANDLER_MSG(cond, kind, msg, file, line, func) \
        do { \
            fprintf(stderr, "\n[FSR3 CONTRACT VIOLATION] %s failed!\n" \
                    "  Condition: %s\n" \
                    "  Message:   %s\n" \
                    "  Location:  %s:%d\n" \
                    "  Function:  %s\n\n", \
                    kind, cond, msg, file, line, func); \
            fflush(stderr); \
            _fsr3_contract_debug_break(); \
        } while(0)

    #define FSR3_EXPECTS(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER(#cond, "PRECONDITION", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ENSURES(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER(#cond, "POSTCONDITION", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_INVARIANT(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER(#cond, "INVARIANT", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ASSERT(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER(#cond, "ASSERTION", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_EXPECTS_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER_MSG(#cond, "PRECONDITION", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ENSURES_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER_MSG(#cond, "POSTCONDITION", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_INVARIANT_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER_MSG(#cond, "INVARIANT", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ASSERT_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_VIOLATION_HANDLER_MSG(#cond, "ASSERTION", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

#else
    // SOFT mode: Log violation but continue execution (Release builds default)

    #define FSR3_CONTRACT_SOFT_LOG(cond, kind, file, line, func) \
        fprintf(stderr, "[FSR3 CONTRACT WARNING] %s failed: %s at %s:%d (%s)\n", \
                kind, cond, file, line, func)

    #define FSR3_CONTRACT_SOFT_LOG_MSG(cond, kind, msg, file, line, func) \
        fprintf(stderr, "[FSR3 CONTRACT WARNING] %s failed: %s — %s at %s:%d (%s)\n", \
                kind, cond, msg, file, line, func)

    #define FSR3_EXPECTS(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG(#cond, "PRECONDITION", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ENSURES(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG(#cond, "POSTCONDITION", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_INVARIANT(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG(#cond, "INVARIANT", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ASSERT(cond) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG(#cond, "ASSERTION", __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_EXPECTS_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG_MSG(#cond, "PRECONDITION", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ENSURES_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG_MSG(#cond, "POSTCONDITION", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_INVARIANT_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG_MSG(#cond, "INVARIANT", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

    #define FSR3_ASSERT_MSG(cond, msg) \
        do { if (!(cond)) { \
            FSR3_CONTRACT_SOFT_LOG_MSG(#cond, "ASSERTION", msg, __FILE__, __LINE__, __func__); \
        } } while(0)

#endif

// =============================================================================
// Debug break implementation (platform-specific)
// =============================================================================

#ifdef _MSC_VER
    // MSVC: Use __debugbreak() for immediate debugger attachment
    static inline void _fsr3_contract_debug_break(void) {
        __debugbreak();
    }
#elif defined(__clang__) || defined(__GNUC__)
    // GCC/Clang: Use __builtin_trap() for immediate SIGILL
    static inline void _fsr3_contract_debug_break(void) {
        __builtin_trap();
    }
#else
    // Fallback: Use abort()
    static inline void _fsr3_contract_debug_break(void) {
        abort();
    }
#endif

// =============================================================================
// Utility macros for common contract patterns
// =============================================================================

/// Check pointer is not null (most common precondition)
#define FSR3_EXPECTS_NOT_NULL(ptr) \
    FSR3_EXPECTS_MSG(ptr != nullptr, "Null pointer detected — expected valid pointer")

/// Check value is within valid range [min, max]
#define FSR3_EXPECTS_RANGE(val, min_val, max_val) \
    FSR3_EXPECTS_MSG(val >= min_val && val <= max_val, \
        "Value out of range — expected [" #min_val ", " #max_val "]")

/// Check Vulkan operation succeeded
#define FSR3_EXPECTS_VK_SUCCESS(vkResult) \
    FSR3_EXPECTS_MSG(vkResult == VK_SUCCESS, \
        "Vulkan operation failed — expected VK_SUCCESS")

/// Check object is in valid state (for use in public methods)
#define FSR3_INVARIANT_VALID_STATE(obj) \
    FSR3_INVARIANT_MSG(obj.is_valid(), "Object in invalid state — invariant violated")

/// Check return value is not null (most common postcondition)
#define FSR3_ENSURES_NOT_NULL(result) \
    FSR3_ENSURES_MSG(result != nullptr, "Postcondition failed — returned null unexpectedly")

/// Check return value is within expected range
#define FSR3_ENSURES_RANGE(result, min_val, max_val) \
    FSR3_ENSURES_MSG(result >= min_val && result <= max_val, \
        "Postcondition failed — result out of expected range")

// =============================================================================
// Class invariant helper — call in constructor, destructor, and public methods
// =============================================================================

/// Place at end of constructor to verify object initialized correctly
#define FSR3_CONSTRUCTOR_INVARIANT(class_name) \
    FSR3_INVARIANT_MSG(is_valid(), #class_name " constructor failed — object not in valid state")

/// Place at beginning of destructor to verify object still valid
#define FSR3_DESTRUCTOR_INVARIANT(class_name) \
    FSR3_INVARIANT_MSG(is_valid(), #class_name " destructor called on invalid object")

/// Place at beginning of public method to verify object state
#define FSR3_METHOD_INVARIANT(class_name) \
    FSR3_INVARIANT_MSG(is_valid(), #class_name " method called on invalid object")

// =============================================================================
// Compile-time contract checks (static_assert wrappers)
// =============================================================================

/// Compile-time precondition: type T must satisfy requirement
#define FSR3_STATIC_EXPECTS(cond, msg) \
    static_assert(cond, "Compile-time precondition violated: " msg)

/// Compile-time invariant: type size must be expected value
#define FSR3_STATIC_SIZE_INVARIANT(type, expected_size) \
    static_assert(sizeof(type) == expected_size, \
        "Size invariant violated: " #type " must be " #expected_size " bytes")

/// Compile-time invariant: type must be trivially copyable (for memcpy safety)
#define FSR3_STATIC_TRIVIALLY_COPYABLE(type) \
    static_assert(std::is_trivially_copyable_v<type>, \
        "Type invariant violated: " #type " must be trivially copyable for safe memcpy")

/// Compile-time invariant: type must be standard layout (for C interop)
#define FSR3_STATIC_STANDARD_LAYOUT(type) \
    static_assert(std::is_standard_layout_v<type>, \
        "Type invariant violated: " #type " must be standard layout for C interop")

#endif // FSR3_CONTRACTS_H