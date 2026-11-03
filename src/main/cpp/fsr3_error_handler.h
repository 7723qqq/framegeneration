#ifndef FSR3_ERROR_HANDLER_H
#define FSR3_ERROR_HANDLER_H

#include <atomic>
#include <mutex>
#include <string>
#include <functional>
#include <chrono>
#include <deque>

enum class FSR3ErrorSeverity {
    INFO,
    WARNING,
    ERROR,
    CRITICAL
};

enum class FSR3ErrorCategory {
    NONE,
    INITIALIZATION,
    VULKAN_API,
    MEMORY,
    TEXTURE,
    SYNCHRONIZATION,
    SHADER,
    PERFORMANCE,
    HARDWARE
};

struct FSR3ErrorInfo {
    FSR3ErrorSeverity severity;
    FSR3ErrorCategory category;
    std::string message;
    std::string file;
    int line;
    uint64_t timestamp;
    bool recovered;
    bool suppressed;

    FSR3ErrorInfo(FSR3ErrorSeverity sev, FSR3ErrorCategory cat,
                  const std::string& msg, const std::string& f, int l)
        : severity(sev), category(cat), message(msg), file(f), line(l),
          timestamp(std::chrono::duration_cast<std::chrono::milliseconds>(
              std::chrono::system_clock::now().time_since_epoch()).count()),
          recovered(false), suppressed(false) {}
};

enum class FSR3RecoveryAction {
    NONE,
    RETRY,
    RECREATE_RESOURCE,
    CLEAR_HISTORY,
    RESET_STATE,
    FALLBACK_TO_SIMPLER_MODE,
    DISABLE_FEATURE
};

struct FSR3SystemState {
    std::atomic<bool> initialized{false};
    std::atomic<bool> initializationAttempted{false};
    std::atomic<bool> errorOccurred{false};
    std::atomic<bool> featureEnabled{true};
    std::atomic<uint32_t> errorCount{0};
    std::atomic<uint32_t> recoveryCount{0};
    std::atomic<int> highestSeverity{static_cast<int>(FSR3ErrorSeverity::INFO)};
    std::atomic<int> lastErrorCategory{static_cast<int>(FSR3ErrorCategory::NONE)};
    std::string lastErrorMessage;
    std::atomic<uint64_t> lastErrorTimestamp{0};
    std::atomic<uint64_t> lastSuccessfulOperationTimestamp{0};
    std::atomic<uint32_t> retryCount{0};
};

class FSR3ErrorHandler {
public:
    static FSR3ErrorHandler& Instance() {
        static FSR3ErrorHandler instance;
        return instance;
    }

    FSR3ErrorHandler(const FSR3ErrorHandler&) = delete;
    FSR3ErrorHandler& operator=(const FSR3ErrorHandler&) = delete;

    void recordError(FSR3ErrorSeverity severity, FSR3ErrorCategory category,
                     const std::string& message, const std::string& file = "", int line = 0) {
        std::lock_guard<std::mutex> lock(mutex_);

        FSR3ErrorInfo error(severity, category, message, file, line);

        errorHistory_.push_back(error);
        if (errorHistory_.size() > maxErrorHistorySize_) {
            errorHistory_.pop_front();
        }

        systemState_.errorCount.fetch_add(1);
        systemState_.lastErrorCategory = category;
        systemState_.lastErrorMessage = message;
        systemState_.lastErrorTimestamp = error.timestamp;

        if (severity > systemState_.highestSeverity) {
            systemState_.highestSeverity = severity;
        }

        if (severity >= FSR3ErrorSeverity::ERROR) {
            systemState_.errorOccurred.store(true, std::memory_order_release);
        }

        logError(error);

        if (errorCallback_) {
            errorCallback_(error);
        }
    }

    bool shouldAttemptRecovery(FSR3ErrorCategory category) {
        if (systemState_.recoveryCount.load() >= maxRecoveryAttempts_) {
            return false;
        }

        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();

        auto timeSinceLastError = now - systemState_.lastErrorTimestamp;
        if (timeSinceLastError < recoveryCooldownMs_) {
            return false;
        }

        return true;
    }

    FSR3RecoveryAction determineRecoveryAction(FSR3ErrorCategory category, uint32_t consecutiveErrors) {
        if (consecutiveErrors == 0) {
            return FSR3RecoveryAction::NONE;
        }

        if (consecutiveErrors == 1) {
            switch (category) {
                case FSR3ErrorCategory::MEMORY:
                    return FSR3RecoveryAction::CLEAR_HISTORY;
                case FSR3ErrorCategory::TEXTURE:
                    return FSR3RecoveryAction::RECREATE_RESOURCE;
                case FSR3ErrorCategory::VULKAN_API:
                    return FSR3RecoveryAction::RETRY;
                default:
                    return FSR3RecoveryAction::NONE;
            }
        }

        if (consecutiveErrors == 2) {
            switch (category) {
                case FSR3ErrorCategory::MEMORY:
                    return FSR3RecoveryAction::CLEAR_HISTORY;
                case FSR3ErrorCategory::TEXTURE:
                    return FSR3RecoveryAction::RECREATE_RESOURCE;
                case FSR3ErrorCategory::SYNCHRONIZATION:
                    return FSR3RecoveryAction::RESET_STATE;
                default:
                    return FSR3RecoveryAction::FALLBACK_TO_SIMPLER_MODE;
            }
        }

        return FSR3RecoveryAction::FALLBACK_TO_SIMPLER_MODE;
    }

    bool attemptRecovery(FSR3RecoveryAction action) {
        systemState_.recoveryCount.fetch_add(1);

        std::function<bool()> resourceCb;
        std::function<void()> clearCb;
        std::function<bool()> resetCb;
        std::function<bool()> fallbackCb;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            resourceCb = resourceRecreationCallback_;
            clearCb = clearHistoryCallback_;
            resetCb = resetStateCallback_;
            fallbackCb = fallbackCallback_;
        }

        switch (action) {
            case FSR3RecoveryAction::RETRY:
                systemState_.retryCount.fetch_add(1);
                if (systemState_.retryCount.load() > 3) {
                    return false;
                }
                return true;

            case FSR3RecoveryAction::RECREATE_RESOURCE:
                if (resourceCb) {
                    return resourceCb();
                }
                return false;

            case FSR3RecoveryAction::CLEAR_HISTORY:
                if (clearCb) {
                    clearCb();
                    return true;
                }
                return false;

            case FSR3RecoveryAction::RESET_STATE:
                if (resetCb) {
                    bool success = resetCb();
                    if (!success) {
                        systemState_.recoveryCount.fetch_sub(1);
                    }
                    return success;
                }
                return false;

            case FSR3RecoveryAction::FALLBACK_TO_SIMPLER_MODE:
                if (fallbackCb) {
                    bool success = fallbackCb();
                    if (!success) {
                        systemState_.recoveryCount.fetch_sub(1);
                    }
                    return success;
                }
                return false;

            case FSR3RecoveryAction::DISABLE_FEATURE:
                systemState_.featureEnabled.store(false, std::memory_order_release);
                return false;

            default:
                return false;
        }
    }

    void setCallbacks(
        std::function<void(const FSR3ErrorInfo&)> errorCallback,
        std::function<bool()> resourceRecreationCallback,
        std::function<void()> clearHistoryCallback,
        std::function<bool()> resetStateCallback,
        std::function<bool()> fallbackCallback
    ) {
        errorCallback_ = errorCallback;
        resourceRecreationCallback_ = resourceRecreationCallback;
        clearHistoryCallback_ = clearHistoryCallback;
        resetStateCallback_ = resetStateCallback;
        fallbackCallback_ = fallbackCallback;
    }

    FSR3SystemState getSystemState() const {
        return systemState_;
    }

    bool isOperational() const {
        return systemState_.featureEnabled.load() &&
               !systemState_.errorOccurred.load();
    }

    bool isInitialized() const {
        return systemState_.initialized.load();
    }

    void markInitialized() {
        systemState_.initialized.store(true, std::memory_order_release);
        systemState_.initializationAttempted.store(true, std::memory_order_release);
        systemState_.errorOccurred.store(false, std::memory_order_release);
        systemState_.errorCount.store(0, std::memory_order_release);
        systemState_.recoveryCount.store(0, std::memory_order_release);
        systemState_.highestSeverity = FSR3ErrorSeverity::INFO;

        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        systemState_.lastSuccessfulOperationTimestamp = now;
    }

    void markShutdown() {
        systemState_.initialized.store(false, std::memory_order_release);
    }

    void recordSuccessfulOperation() {
        systemState_.errorOccurred.store(false, std::memory_order_release);
        systemState_.recoveryCount.store(0, std::memory_order_release);
        systemState_.retryCount.store(0, std::memory_order_release);

        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        systemState_.lastSuccessfulOperationTimestamp = now;
    }

    void resetErrorState() {
        systemState_.errorOccurred.store(false, std::memory_order_release);
        systemState_.errorCount.store(0, std::memory_order_release);
        systemState_.recoveryCount.store(0, std::memory_order_release);
        systemState_.retryCount.store(0, std::memory_order_release);
        systemState_.highestSeverity = FSR3ErrorSeverity::INFO;
    }

    std::deque<FSR3ErrorInfo> getErrorHistory() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return errorHistory_;
    }

    void clearErrorHistory() {
        std::lock_guard<std::mutex> lock(mutex_);
        errorHistory_.clear();
    }

    static const char* severityToString(FSR3ErrorSeverity severity) {
        switch (severity) {
            case FSR3ErrorSeverity::INFO: return "INFO";
            case FSR3ErrorSeverity::WARNING: return "WARNING";
            case FSR3ErrorSeverity::ERROR: return "ERROR";
            case FSR3ErrorSeverity::CRITICAL: return "CRITICAL";
            default: return "UNKNOWN";
        }
    }

    static const char* categoryToString(FSR3ErrorCategory category) {
        switch (category) {
            case FSR3ErrorCategory::NONE: return "NONE";
            case FSR3ErrorCategory::INITIALIZATION: return "INITIALIZATION";
            case FSR3ErrorCategory::VULKAN_API: return "VULKAN_API";
            case FSR3ErrorCategory::MEMORY: return "MEMORY";
            case FSR3ErrorCategory::TEXTURE: return "TEXTURE";
            case FSR3ErrorCategory::SYNCHRONIZATION: return "SYNCHRONIZATION";
            case FSR3ErrorCategory::SHADER: return "SHADER";
            case FSR3ErrorCategory::PERFORMANCE: return "PERFORMANCE";
            case FSR3ErrorCategory::HARDWARE: return "HARDWARE";
            default: return "UNKNOWN";
        }
    }

private:
    FSR3ErrorHandler() = default;

    void logError(const FSR3ErrorInfo& error) {
        const char* sevStr = severityToString(error.severity);
        const char* catStr = categoryToString(error.category);

        if (error.file.empty()) {
            printf("[%s][%s] %s\n", sevStr, catStr, error.message.c_str());
        } else {
            printf("[%s][%s] %s (%s:%d)\n", sevStr, catStr,
                   error.message.c_str(), error.file.c_str(), error.line);
        }
    }

    std::mutex mutex_;
    std::deque<FSR3ErrorInfo> errorHistory_;
    FSR3SystemState systemState_;

    static constexpr size_t maxErrorHistorySize_ = 100;
    static constexpr uint32_t maxRecoveryAttempts_ = 5;
    static constexpr uint64_t recoveryCooldownMs_ = 1000;

    std::function<void(const FSR3ErrorInfo&)> errorCallback_;
    std::function<bool()> resourceRecreationCallback_;
    std::function<void()> clearHistoryCallback_;
    std::function<bool()> resetStateCallback_;
    std::function<bool()> fallbackCallback_;
};

#define FSR3_ERROR(category, message) \
    FSR3ErrorHandler::Instance().recordError( \
        FSR3ErrorSeverity::ERROR, \
        FSR3ErrorCategory::category, \
        message, \
        __FILE__, \
        __LINE__ \
    )

#define FSR3_WARNING(category, message) \
    FSR3ErrorHandler::Instance().recordError( \
        FSR3ErrorSeverity::WARNING, \
        FSR3ErrorCategory::category, \
        message, \
        __FILE__, \
        __LINE__ \
    )

#define FSR3_INFO(category, message) \
    FSR3ErrorHandler::Instance().recordError( \
        FSR3ErrorSeverity::INFO, \
        FSR3ErrorCategory::category, \
        message \
    )

#define FSR3_CRITICAL(category, message) \
    FSR3ErrorHandler::Instance().recordError( \
        FSR3ErrorSeverity::CRITICAL, \
        FSR3ErrorCategory::category, \
        message, \
        __FILE__, \
        __LINE__ \
    )

#define FSR3_TRY_RECOVERY(category, operation, fallbackResult) \
    ([&]() { \
        auto _category_ = FSR3ErrorCategory::category; \
        if (FSR3ErrorHandler::Instance().shouldAttemptRecovery(_category_)) { \
            auto _action_ = FSR3ErrorHandler::Instance().determineRecoveryAction( \
                _category_, 0); \
            if (_action_ != FSR3RecoveryAction::NONE) { \
                if (FSR3ErrorHandler::Instance().attemptRecovery(_action_)) { \
                    return operation; \
                } \
            } \
        } \
        return fallbackResult; \
    })()

#endif
