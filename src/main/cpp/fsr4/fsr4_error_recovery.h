#pragma once

#include <mutex>
#include <atomic>
#include <string>
#include <functional>
#include <chrono>

#ifdef None
#undef None
#endif

namespace fsr4 {
namespace vulkan {

class ErrorRecoveryManager {
public:
    enum class FallbackMode {
        None,
        EASUClassic,
        Bilinear,
        CopyOnly
    };

    enum class ErrorState {
        OK,
        SoftError,
        HardError,
        Recovering
    };

    ErrorRecoveryManager();

    void setErrorState(ErrorState state, const char* message);
    void clearErrorState();
    bool shouldRecover() const;
    void setFallbackMode(FallbackMode mode);
    void setErrorCallback(std::function<void(const char*, ErrorState)> callback);

    ErrorState getErrorState() const { return errorState_.load(std::memory_order_acquire); }
    FallbackMode getFallbackMode() const { return fallbackMode_; }
    int getConsecutiveErrors() const { return consecutiveErrors_.load(std::memory_order_relaxed); }
    std::string getLastErrorMessage() const;
    uint64_t getLastErrorTimeNs() const { return lastErrorTimeNs_.load(std::memory_order_relaxed); }

    bool isInErrorState() const { return errorState_.load(std::memory_order_acquire) != ErrorState::OK; }
    bool hasFallbackEnabled() const { return fallbackMode_ != FallbackMode::None; }

    void configure(bool autoRecover, bool enableFallback, int maxErrors, int retryCount, uint64_t retryDelayMs);

private:
    std::atomic<ErrorState> errorState_{ErrorState::OK};
    std::atomic<int> consecutiveErrors_{0};
    std::atomic<uint64_t> lastErrorTimeNs_{0};
    FallbackMode fallbackMode_{FallbackMode::None};

    bool autoRecoverEnabled_{true};
    bool enableFallbackOnError_{true};
    int maxConsecutiveErrors_{3};
    int recoveryRetryCount_{3};
    uint64_t recoveryRetryDelayMs_{100};

    mutable std::mutex mutex_;
    std::string lastErrorMessage_;
    std::function<void(const char*, ErrorState)> errorCallback_;
};

struct PerformanceTracker {
    uint64_t totalDispatches{0};
    uint64_t failedDispatches{0};
    uint64_t totalDispatchTimeNs{0};
    uint64_t lastDispatchTimeNs{0};
    uint64_t minDispatchTimeNs{UINT64_MAX};
    uint64_t maxDispatchTimeNs{0};

    void recordDispatch(uint64_t timeNs, bool success);
    void reset();
    double getAverageDispatchTimeMs() const;
    double getSuccessRate() const;
};

} // namespace vulkan
} // namespace fsr4
