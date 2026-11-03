#pragma once

// ============================================================================
// zerocopy_runtime_verifier.h
// Runtime verification system for ZeroCopy interop resources.
//
// Extracted from fsr3_zerocopy_impl.h to reduce header bloat and improve
// compile times. Provides checkpoint-based runtime validation of Vulkan/GL
// shared resources.
// ============================================================================

#include <functional>
#include <mutex>
#include <string>
#include <vector>

#ifndef ZEROCOPY_LOG_INFO
#define ZEROCOPY_LOG_INFO(fmt, ...) printf("[ZeroCopy] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef ZEROCOPY_LOG_ERROR
#define ZEROCOPY_LOG_ERROR(fmt, ...) printf("[ZeroCopy ERROR] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef ZEROCOPY_LOG_WARN
#define ZEROCOPY_LOG_WARN(fmt, ...) printf("[ZeroCopy WARN] " fmt "\n", ##__VA_ARGS__)
#endif

namespace framegen {
namespace zerocopy {

struct VerificationCheckpoint {
    const char* name;
    std::function<bool()> check;
    std::function<void()> onFailure;
    bool passed;
    std::string errorMessage;
};

class RuntimeVerifier {
private:
    std::vector<VerificationCheckpoint> checkpoints;
    std::mutex mutex;
    bool enabled = true;
    int passedCount = 0;
    int failedCount = 0;
public:
    static RuntimeVerifier& GetInstance() {
        static RuntimeVerifier instance;
        return instance;
    }
    void SetEnabled(bool enable) {
        std::lock_guard<std::mutex> lock(mutex);
        enabled = enable;
    }
    bool IsEnabled() const {
        return enabled;
    }
    void AddCheckpoint(
        const char* name,
        std::function<bool()> check,
        std::function<void()> onFailure
    );
    void ClearCheckpoints();
    bool RunAllChecks();
    void PrintReport() const;
    double GetPassRate() const;
    int GetPassedCount() const { return passedCount; }
    int GetFailedCount() const { return failedCount; }
    int GetTotalCount() const { return static_cast<int>(checkpoints.size()); }
};

} // namespace zerocopy
} // namespace framegen
