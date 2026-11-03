#pragma once
#include <cstdint>
#include <unordered_set>
#include <mutex>

namespace fsr {

class HandleRegistry {
public:
    static HandleRegistry& Instance() {
        static HandleRegistry instance;
        return instance;
    }

    uintptr_t Register(void* ptr) {
        if (!ptr) return 0;
        uintptr_t handle = reinterpret_cast<uintptr_t>(ptr);
        std::lock_guard<std::mutex> lock(mutex_);
        validHandles_.insert(handle);
        return handle;
    }

    bool Validate(uintptr_t handle) const {
        if (handle == 0) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        return validHandles_.count(handle) > 0;
    }

    void Unregister(uintptr_t handle) {
        if (handle == 0) return;
        std::lock_guard<std::mutex> lock(mutex_);
        validHandles_.erase(handle);
    }

    template<typename T>
    T* ValidateAndCast(uintptr_t handle) const {
        if (!Validate(handle)) return nullptr;
        return reinterpret_cast<T*>(handle);
    }

private:
    HandleRegistry() = default;
    std::unordered_set<uintptr_t> validHandles_;
    mutable std::mutex mutex_;
};

// Convenience macros
#define FSR_REGISTER_HANDLE(ptr) fsr::HandleRegistry::Instance().Register(ptr)
#define FSR_VALIDATE_HANDLE(handle) fsr::HandleRegistry::Instance().Validate(handle)
#define FSR_VALIDATE_AND_CAST(T, handle) fsr::HandleRegistry::Instance().ValidateAndCast<T>(handle)
#define FSR_UNREGISTER_HANDLE(handle) fsr::HandleRegistry::Instance().Unregister(handle)

} // namespace fsr
