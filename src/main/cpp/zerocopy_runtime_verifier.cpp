// ============================================================================
// zerocopy_runtime_verifier.cpp
// Implementation of RuntimeVerifier — extracted from fsr3_zerocopy_impl.h
// ============================================================================

#include "zerocopy_runtime_verifier.h"

namespace framegen {
namespace zerocopy {

void RuntimeVerifier::AddCheckpoint(
    const char* name,
    std::function<bool()> check,
    std::function<void()> onFailure
) {
    std::lock_guard<std::mutex> lock(mutex);
    checkpoints.push_back({name, check, onFailure, false, ""});
}

void RuntimeVerifier::ClearCheckpoints() {
    std::lock_guard<std::mutex> lock(mutex);
    checkpoints.clear();
    passedCount = 0;
    failedCount = 0;
}

bool RuntimeVerifier::RunAllChecks() {
    std::vector<std::function<void()>> pendingCallbacks;
    bool allPassed = true;

    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!enabled) {
            return true;
        }
        passedCount = 0;
        failedCount = 0;
        ZEROCOPY_LOG_INFO("========== Runtime verification started ==========");
        for (auto& cp : checkpoints) {
            try {
                cp.passed = cp.check();
                if (!cp.passed) {
                    cp.errorMessage = "Verification failed";
                    ZEROCOPY_LOG_ERROR("X Verification failed: %s", cp.name);
                    if (cp.onFailure) {
                        pendingCallbacks.push_back(cp.onFailure);
                    }
                    allPassed = false;
                    failedCount++;
                } else {
                    cp.errorMessage = "";
                    ZEROCOPY_LOG_INFO("Checkmark Verification passed: %s", cp.name);
                    passedCount++;
                }
            } catch (const std::exception& e) {
                cp.passed = false;
                cp.errorMessage = e.what();
                ZEROCOPY_LOG_ERROR("X Verification exception: %s - %s", cp.name, e.what());
                if (cp.onFailure) {
                    pendingCallbacks.push_back(cp.onFailure);
                }
                allPassed = false;
                failedCount++;
            }
        }
        ZEROCOPY_LOG_INFO("========== Verification summary: %d/%d passed ==========",
                          passedCount, (int)checkpoints.size());
    }

    for (const auto& callback : pendingCallbacks) {
        try {
            callback();
        } catch (const std::exception& e) {
            ZEROCOPY_LOG_ERROR("Exception in failure callback: %s", e.what());
        }
    }

    return allPassed;
}

void RuntimeVerifier::PrintReport() const {
    ZEROCOPY_LOG_INFO("=== Runtime verification report ===");
    ZEROCOPY_LOG_INFO("  Total checkpoints: %d", (int)checkpoints.size());
    ZEROCOPY_LOG_INFO("  Passed: %d", passedCount);
    ZEROCOPY_LOG_INFO("  Failed: %d", failedCount);
    ZEROCOPY_LOG_INFO("  Pass rate: %.1f%%", GetPassRate());
    if (failedCount > 0) {
        ZEROCOPY_LOG_INFO("  Failed checkpoints:");
        for (const auto& cp : checkpoints) {
            if (!cp.passed) {
                ZEROCOPY_LOG_INFO("    - %s: %s", cp.name, cp.errorMessage.c_str());
            }
        }
    }
}

double RuntimeVerifier::GetPassRate() const {
    if (checkpoints.empty()) return 0.0;
    return static_cast<double>(passedCount) / static_cast<double>(checkpoints.size()) * 100.0;
}

} // namespace zerocopy
} // namespace framegen
