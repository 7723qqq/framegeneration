/**
 * @file fsr_logger.h
 * @brief FSR Unified Logging System
 *
 * DEPRECATED: This file is kept for backward compatibility only.
 * Please use "fsr_log.h" for all new code.
 *
 * This file provides a unified logging interface with the following levels:
 *   - LOGI: Information log
 *   - LOGD: Debug log
 *   - LOGW: Warning log
 *   - LOGE: Error log
 *
 * Usage:
 *   #include "fsr_logger.h"
 *   LOGI("This is an info message: %d", value);
 *   LOGE("This is an error: %s", errorStr);
 *
 * For new code, please use "fsr_log.h" instead:
 *   #include "fsr_log.h"
 *   FSR_LOG_INFO("This is an info message: %d", value);
 *   FSR_LOG_ERROR("This is an error: %s", errorStr);
 */

// Must undef constants BEFORE any includes - Windows SDK defines it as a macro
#ifdef constants
#undef constants
#endif

#pragma once

// Prevent Windows macros interference
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

// Include the unified logging system
#include "fsr_log.h"
