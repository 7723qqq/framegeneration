#pragma once

#include <mutex>
#include <shared_mutex>
#include <atomic>
#include <memory>
#include <array>
#include "fsr3_threading.h"

namespace fsr3 {
namespace state {

struct FSRContextData {
    void* vkInstance{nullptr};
    void* vkPhysicalDevice{nullptr};
    void* vkDevice{nullptr};
    void* vkQueue{nullptr};
    void* vkCommandPool{nullptr};
    uint32_t renderWidth{0};
    uint32_t renderHeight{0};
    uint32_t displayWidth{0};
    uint32_t displayHeight{0};
    int version{3};
    bool contextCreated{false};
};

class GlobalState {
public:
    static GlobalState& Instance() {
        static GlobalState instance;
        return instance;
    }
    void SetInitialized(bool value) {
        initialized_.store(value, std::memory_order_release);
    }
    bool IsInitialized() const {
        return initialized_.load(std::memory_order_acquire);
    }
    void SetFSRVersion(int version) {
        fsrVersion_.store(version, std::memory_order_release);
    }
    int GetFSRVersion() const {
        return fsrVersion_.load(std::memory_order_acquire);
    }
    void SetFrameGenEnabled(bool enabled) {
        frameGenEnabled_.store(enabled, std::memory_order_release);
    }
    bool IsFrameGenEnabled() const {
        return frameGenEnabled_.load(std::memory_order_acquire);
    }
    void SetDebugEnabled(bool enabled) {
        debugEnabled_.store(enabled, std::memory_order_release);
    }
    bool IsDebugEnabled() const {
        return debugEnabled_.load(std::memory_order_acquire);
    }
    uint64_t IncrementFrameIndex() {
        return frameIndex_.fetch_add(1, std::memory_order_relaxed);
    }
    uint64_t GetFrameIndex() const {
        return frameIndex_.load(std::memory_order_relaxed);
    }
    void SetFrameIndex(uint64_t value) {
        frameIndex_.store(value, std::memory_order_relaxed);
    }
    uint64_t IncrementTotalFrames() {
        return totalFrames_.fetch_add(1, std::memory_order_relaxed);
    }
    uint64_t GetTotalFrames() const {
        return totalFrames_.load(std::memory_order_relaxed);
    }
    void SetTotalFrames(uint64_t value) {
        totalFrames_.store(value, std::memory_order_relaxed);
    }
    void SetSharpness(float value) {
        sharpness_.store(value, std::memory_order_relaxed);
    }
    float GetSharpness() const {
        return sharpness_.load(std::memory_order_relaxed);
    }
    void SetFrameTimeDelta(float value) {
        frameTimeDelta_.store(value, std::memory_order_relaxed);
    }
    float GetFrameTimeDelta() const {
        return frameTimeDelta_.load(std::memory_order_relaxed);
    }
    void SetCameraNear(float value) {
        cameraNear_.store(value, std::memory_order_relaxed);
    }
    float GetCameraNear() const {
        return cameraNear_.load(std::memory_order_relaxed);
    }
    void SetCameraFar(float value) {
        cameraFar_.store(value, std::memory_order_relaxed);
    }
    float GetCameraFar() const {
        return cameraFar_.load(std::memory_order_relaxed);
    }
    void SetDepthInverted(bool value) {
        depthInverted_.store(value, std::memory_order_relaxed);
    }
    bool IsDepthInverted() const {
        return depthInverted_.load(std::memory_order_relaxed);
    }
    void SetDepthInfinite(bool value) {
        depthInfinite_.store(value, std::memory_order_relaxed);
    }
    bool IsDepthInfinite() const {
        return depthInfinite_.load(std::memory_order_relaxed);
    }
    FSRContextData& GetContextData() {
        std::unique_lock<std::shared_mutex> lock(contextMutex_);
        return contextData_;
    }
    const FSRContextData& GetContextData() const {
        std::shared_lock<std::shared_mutex> lock(contextMutex_);
        return contextData_;
    }
    void UpdateContextData(const FSRContextData& data) {
        std::unique_lock<std::shared_mutex> lock(contextMutex_);
        contextData_ = data;
    }
    threading::FrameStats& GetFrameStats() {
        return frameStats_;
    }
    const threading::FrameStats& GetFrameStats() const {
        return frameStats_;
    }
    void Reset() {
        SetInitialized(false);
        SetFSRVersion(3);
        SetFrameGenEnabled(false);
        SetDebugEnabled(false);
        SetFrameIndex(0);
        SetTotalFrames(0);
        SetSharpness(0.8f);
        SetFrameTimeDelta(16.67f);
        SetCameraNear(0.1f);
        SetCameraFar(1000.0f);
        SetDepthInverted(false);
        SetDepthInfinite(false);
        {
            std::unique_lock<std::shared_mutex> lock(contextMutex_);
            contextData_ = FSRContextData{};
        }
        frameStats_.Reset();
    }

private:
    GlobalState() = default;
    GlobalState(const GlobalState&) = delete;
    GlobalState& operator=(const GlobalState&) = delete;
    std::atomic<bool> initialized_{false};
    std::atomic<int> fsrVersion_{3};
    std::atomic<bool> frameGenEnabled_{false};
    std::atomic<bool> debugEnabled_{false};
    std::atomic<uint64_t> frameIndex_{0};
    std::atomic<uint64_t> totalFrames_{0};
    std::atomic<float> sharpness_{0.8f};
    std::atomic<float> frameTimeDelta_{16.67f};
    std::atomic<float> cameraNear_{0.1f};
    std::atomic<float> cameraFar_{1000.0f};
    std::atomic<bool> depthInverted_{false};
    std::atomic<bool> depthInfinite_{false};
    mutable std::shared_mutex contextMutex_;
    FSRContextData contextData_;
    threading::FrameStats frameStats_;
};

class MVPMatrixCache {
public:
    static MVPMatrixCache& Instance() {
        static MVPMatrixCache instance;
        return instance;
    }
    void SetCurrentMatrices(const float* view, const float* projection) {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        std::copy(view, view + 16, currentView_.begin());
        std::copy(projection, projection + 16, currentProjection_.begin());
        matricesInitialized_ = true;
    }
    void SetPreviousMatrices(const float* view, const float* projection) {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        std::copy(view, view + 16, previousView_.begin());
        std::copy(projection, projection + 16, previousProjection_.begin());
    }
    void GetCurrentMatrices(float* view, float* projection) const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        std::copy(currentView_.begin(), currentView_.end(), view);
        std::copy(currentProjection_.begin(), currentProjection_.end(), projection);
    }
    void GetPreviousMatrices(float* view, float* projection) const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        std::copy(previousView_.begin(), previousView_.end(), view);
        std::copy(previousProjection_.begin(), previousProjection_.end(), projection);
    }
    void AdvanceFrame() {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        previousView_ = currentView_;
        previousProjection_ = currentProjection_;
    }
    bool IsInitialized() const {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        return matricesInitialized_;
    }
    void Reset() {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        for (int i = 0; i < 16; ++i) {
            currentView_[i] = 0.0f;
            currentProjection_[i] = 0.0f;
            previousView_[i] = 0.0f;
            previousProjection_[i] = 0.0f;
        }
        currentView_[0] = currentView_[5] = currentView_[10] = currentView_[15] = 1.0f;
        currentProjection_[0] = currentProjection_[5] = currentProjection_[10] = currentProjection_[15] = 1.0f;
        previousView_[0] = previousView_[5] = previousView_[10] = previousView_[15] = 1.0f;
        previousProjection_[0] = previousProjection_[5] = previousProjection_[10] = previousProjection_[15] = 1.0f;
        matricesInitialized_ = false;
    }

private:
    MVPMatrixCache() {
        Reset();
    }
    MVPMatrixCache(const MVPMatrixCache&) = delete;
    MVPMatrixCache& operator=(const MVPMatrixCache&) = delete;
    mutable std::shared_mutex mutex_;
    std::array<float, 16> currentView_;
    std::array<float, 16> currentProjection_;
    std::array<float, 16> previousView_;
    std::array<float, 16> previousProjection_;
    bool matricesInitialized_{false};
};

class TextureRegistry {
public:
    static TextureRegistry& Instance() {
        static TextureRegistry instance;
        return instance;
    }
    struct TextureInfo {
        uint32_t glTextureId{0};
        uint32_t width{0};
        uint32_t height{0};
        uint32_t format{0};
        bool isDepth{false};
        bool isRenderTarget{false};
    };
    jlong RegisterTexture(const TextureInfo& info) {
        jlong handle = nextHandle_.fetch_add(1, std::memory_order_relaxed);
        textures_.Insert(handle, info);
        return handle;
    }
    bool GetTexture(jlong handle, TextureInfo& info) const {
        return textures_.Find(handle, info);
    }
    bool RemoveTexture(jlong handle) {
        return textures_.Erase(handle);
    }
    size_t GetTextureCount() const {
        return textures_.Size();
    }
    void Clear() {
        textures_.Clear();
        nextHandle_.store(1, std::memory_order_relaxed);
    }

private:
    TextureRegistry() = default;
    TextureRegistry(const TextureRegistry&) = delete;
    TextureRegistry& operator=(const TextureRegistry&) = delete;
    std::atomic<jlong> nextHandle_{1};
    threading::ConcurrentHashMap<jlong, TextureInfo> textures_;
};

inline void InitializeState() {
    GlobalState::Instance().Reset();
    MVPMatrixCache::Instance().Reset();
    TextureRegistry::Instance().Clear();
    threading::InitializeThreading();
}

inline void ShutdownState() {
    threading::ShutdownThreading();
    TextureRegistry::Instance().Clear();
    GlobalState::Instance().Reset();
}

}
}
