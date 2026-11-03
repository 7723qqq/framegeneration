#pragma once

/**
 * @file gl_sync_gate.h
 * @brief glFinish gating helpers for CI toggles (FRAMEGEN_DISABLE_GLFINISH=1).
 */

#ifdef _WIN32
#include <cstdlib> // ::getenv on MSVC
#else
#include <stdlib.h> // ::getenv on POSIX
#endif
#include <cstring> // ::strcmp

namespace gl_sync_gate {

inline bool IsEnvSetTrue(const char* name) {
    const char* val = getenv(name);
    if (val == nullptr || val[0] == '\0') {
        return false;
    }
    // "1", "true", "yes", "on" -> true
    if (val[0] == '1' || val[0] == 't' || val[0] == 'T' ||
        val[0] == 'y' || val[0] == 'Y') {
        return true;
    }
    return false;
}

inline bool IsGpuBlockingSyncDisabled() {
    static bool checked = false;
    static bool disabled = false;
    if (!checked) {
        disabled = IsEnvSetTrue("FRAMEGEN_DISABLE_GLFINISH");
        checked = true;
    }
    return disabled;
}

inline bool ShouldCallGpuBlockingSync(const char* call_site = nullptr) {
    (void)call_site; // reserved for future logging
    if (IsGpuBlockingSyncDisabled()) {
        return false;
    }
    return true;
}

} // namespace gl_sync_gate
