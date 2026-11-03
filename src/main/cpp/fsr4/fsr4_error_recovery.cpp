#include "fsr4_error_recovery.h"
#include "fsr4_log.h"

namespace fsr4 {
namespace vulkan {

ErrorRecoveryManager::ErrorRecoveryManager() = default;

void ErrorRecoveryManager::setErrorState(ErrorState state, const char* message) {
    std::lock_guard<std::mutex> lock(mutex_);

    errorState_.store(state, std::memory_order_release);
    lastErrorMessage_ = message ? message : "Unknown error";
    lastErrorTimeNs_.store(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count(),
        std::memory_order_relaxed);

    int errors = consecutiveErrors_.fetch_add(1, std::memory_order_relaxed) + 1;

    FSR4_LOG_ERROR("[ErrorRecovery] State: %d, msg: %s, consecutive: %d",
                   static_cast<int>(state), lastErrorMessage_.c_str(), errors);

    if (errorCallback_) {
        errorCallback_(lastErrorMessage_.c_str(), state);
    }

    if (errors >= maxConsecutiveErrors_ && enableFallbackOnError_) {
        FSR4_LOG_WARN("[ErrorRecovery] Max consecutive errors (%d), enabling fallback", maxConsecutiveErrors_);
        fallbackMode_ = FallbackMode::EASUClassic;
    }
}

void ErrorRecoveryManager::clearErrorState() {
    std::lock_guard<std::mutex> lock(mutex_);

    errorState_.store(ErrorState::OK, std::memory_order_release);
    consecutiveErrors_.store(0, std::memory_order_relaxed);
    lastErrorMessage_.clear();

    FSR4_LOG_INFO("[ErrorRecovery] State cleared");
}

bool ErrorRecoveryManager::shouldRecover() const {
    return consecutiveErrors_.load(std::memory_order_relaxed) < maxConsecutiveErrors_ &&
           errorState_.load(std::memory_order_acquire) != ErrorState::Recovering &&
           autoRecoverEnabled_;
}

void ErrorRecoveryManager::setFallbackMode(FallbackMode mode) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (fallbackMode_ != mode) {
        FSR4_LOG_INFO("[ErrorRecovery] Fallback: %d -> %d",
                       static_cast<int>(fallbackMode_), static_cast<int>(mode));
        fallbackMode_ = mode;
    }
}

void ErrorRecoveryManager::setErrorCallback(std::function<void(const char*, ErrorState)> callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    errorCallback_ = std::move(callback);
}

std::string ErrorRecoveryManager::getLastErrorMessage() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastErrorMessage_;
}

void ErrorRecoveryManager::configure(bool autoRecover, bool enableFallback,
                                      int maxErrors, int retryCount, uint64_t retryDelayMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    autoRecoverEnabled_ = autoRecover;
    enableFallbackOnError_ = enableFallback;
    maxConsecutiveErrors_ = maxErrors;
    recoveryRetryCount_ = retryCount;
    recoveryRetryDelayMs_ = retryDelayMs;
}


// PerformanceTracker implementation

void PerformanceTracker::recordDispatch(uint64_t timeNs, bool success) {
    totalDispatches++;
    totalDispatchTimeNs += timeNs;
    lastDispatchTimeNs = timeNs;

    if (!success) {
        failedDispatches++;
    }

    if (timeNs < minDispatchTimeNs) {
        minDispatchTimeNs = timeNs;
    }
    if (timeNs > maxDispatchTimeNs) {
        maxDispatchTimeNs = timeNs;
    }
}

void PerformanceTracker::reset() {
    totalDispatches = 0;
    failedDispatches = 0;
    totalDispatchTimeNs = 0;
    lastDispatchTimeNs = 0;
    minDispatchTimeNs = UINT64_MAX;
    maxDispatchTimeNs = 0;
}

double PerformanceTracker::getAverageDispatchTimeMs() const {
    if (totalDispatches == 0) return 0.0;
    return static_cast<double>(totalDispatchTimeNs / totalDispatches) / 1000000.0;
}

double PerformanceTracker::getSuccessRate() const {
    if (totalDispatches == 0) return 100.0;
    return 100.0 * (1.0 - static_cast<double>(failedDispatches) / static_cast<double>(totalDispatches));
}

} // namespace vulkan
} // namespace fsr4
