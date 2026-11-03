#pragma once

#include <cstdio>
#include <cstdarg>

// ============================================================================
// FSR4 Logging Macros
// ============================================================================

// Note: These are basic logging macros.
// For production, consider integrating with the project's existing logging system.

#ifndef FSR4_LOG_LEVEL
#define FSR4_LOG_LEVEL 2  // 0=ERROR, 1=WARN, 2=INFO, 3=DEBUG
#endif

#define FSR4_LOG_ERROR(fmt, ...) \
    do { if (FSR4_LOG_LEVEL >= 0) fprintf(stderr, "[FSR4 ERROR] " fmt "\n", ##__VA_ARGS__); } while(0)

#define FSR4_LOG_WARN(fmt, ...) \
    do { if (FSR4_LOG_LEVEL >= 1) fprintf(stdout, "[FSR4 WARN] " fmt "\n", ##__VA_ARGS__); } while(0)

#define FSR4_LOG_INFO(fmt, ...) \
    do { if (FSR4_LOG_LEVEL >= 2) fprintf(stdout, "[FSR4 INFO] " fmt "\n", ##__VA_ARGS__); } while(0)

#define FSR4_LOG_DEBUG(fmt, ...) \
    do { if (FSR4_LOG_LEVEL >= 3) fprintf(stdout, "[FSR4 DEBUG] " fmt "\n", ##__VA_ARGS__); } while(0)

// ============================================================================
// Assert Macro
// ============================================================================

#ifndef FSR4_ASSERT
#ifdef _DEBUG
#include <cstdlib>
#define FSR4_ASSERT(cond, msg) \
    do { if (!(cond)) { \
        FSR4_LOG_ERROR("Assertion failed: %s", msg); \
        exit(1); \
    }} while(0)
#else
#define FSR4_ASSERT(cond, msg) ((void)0)
#endif
#endif
