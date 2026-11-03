// fsr_jni_config_test_impl.cpp
// Lightweight standalone reimplementation of config/state accessor functions
// for unit testing. Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production config/state accessor functions
// in fsr_jni_fsr3_config.cpp and fsr_jni_vulkan_native.cpp.
//
// These functions mirror the atomic global accessors used by the production
// JNI layer when reading/writing config/state values. The production versions
// in fsr_jni_globals.cpp define the actual atomic globals; this test impl
// defines its own local copies so tests can run without linking against
// fsr_jni_globals.cpp.

#include <atomic>
#include <cstdint>

namespace fsr3 {
namespace config_test {

// ============================================================================
// Local atomic globals (standalone copies for testing)
// Default values must match the production defaults in fsr_jni_globals.cpp
// ============================================================================

namespace {
std::atomic<int> g_fsrVersion{3};
std::atomic<bool> g_frameGenerationEnabled{true};
std::atomic<float> g_renderScale{1.0f};
std::atomic<bool> g_hdrEnabled{false};
std::atomic<int> g_depthBufferWidth{0};
std::atomic<int> g_depthBufferHeight{0};
std::atomic<int> g_reactiveMaskWidth{0};
std::atomic<int> g_reactiveMaskHeight{0};
std::atomic<float> g_reactiveMaskThresholdHigh{0.8f};
std::atomic<float> g_reactiveMaskThresholdLow{0.2f};
std::atomic<float> g_uiOpacity{1.0f};
std::atomic<bool> g_autoDetectTransparency{false};
std::atomic<bool> g_useAlphaBlend{true};
std::atomic<int> g_interpolationRatio{50};
std::atomic<bool> g_useReverseZ{false};
}  // anonymous namespace

// ============================================================================
// FSR version
// ============================================================================

int getFsrVersion() {
    return g_fsrVersion.load();
}

void setFsrVersion(int version) {
    g_fsrVersion.store(version);
}

// ============================================================================
// Frame generation enabled
// ============================================================================

bool isFrameGenerationEnabled() {
    return g_frameGenerationEnabled.load();
}

void setFrameGenerationEnabled(bool enabled) {
    g_frameGenerationEnabled.store(enabled);
}

// ============================================================================
// Render scale
// ============================================================================

float getRenderScale() {
    return g_renderScale.load();
}

void setRenderScale(float scale) {
    g_renderScale.store(scale);
}

// ============================================================================
// HDR enabled
// ============================================================================

bool isHdrEnabled() {
    return g_hdrEnabled.load();
}

void setHdrEnabled(bool enabled) {
    g_hdrEnabled.store(enabled);
}

// ============================================================================
// Depth buffer dimensions
// ============================================================================

int getDepthBufferWidth() {
    return g_depthBufferWidth.load();
}

void setDepthBufferWidth(int w) {
    g_depthBufferWidth.store(w);
}

int getDepthBufferHeight() {
    return g_depthBufferHeight.load();
}

void setDepthBufferHeight(int h) {
    g_depthBufferHeight.store(h);
}

// ============================================================================
// Reactive mask dimensions
// ============================================================================

int getReactiveMaskWidth() {
    return g_reactiveMaskWidth.load();
}

void setReactiveMaskWidth(int w) {
    g_reactiveMaskWidth.store(w);
}

int getReactiveMaskHeight() {
    return g_reactiveMaskHeight.load();
}

void setReactiveMaskHeight(int h) {
    g_reactiveMaskHeight.store(h);
}

// ============================================================================
// Reactive mask thresholds
// ============================================================================

float getReactiveMaskThresholdHigh() {
    return g_reactiveMaskThresholdHigh.load();
}

void setReactiveMaskThresholdHigh(float v) {
    g_reactiveMaskThresholdHigh.store(v);
}

float getReactiveMaskThresholdLow() {
    return g_reactiveMaskThresholdLow.load();
}

void setReactiveMaskThresholdLow(float v) {
    g_reactiveMaskThresholdLow.store(v);
}

// ============================================================================
// UI opacity
// ============================================================================

float getUiOpacity() {
    return g_uiOpacity.load();
}

void setUiOpacity(float opacity) {
    g_uiOpacity.store(opacity);
}

// ============================================================================
// Auto-detect transparency
// ============================================================================

bool isAutoDetectTransparency() {
    return g_autoDetectTransparency.load();
}

void setAutoDetectTransparency(bool enabled) {
    g_autoDetectTransparency.store(enabled);
}

// ============================================================================
// Use alpha blend
// ============================================================================

bool isUseAlphaBlend() {
    return g_useAlphaBlend.load();
}

void setUseAlphaBlend(bool enabled) {
    g_useAlphaBlend.store(enabled);
}

// ============================================================================
// Interpolation ratio
// ============================================================================

int getInterpolationRatio() {
    return g_interpolationRatio.load();
}

void setInterpolationRatio(int ratio) {
    g_interpolationRatio.store(ratio);
}

// ============================================================================
// Use Reverse-Z
// ============================================================================

bool isUseReverseZ() {
    return g_useReverseZ.load();
}

void setUseReverseZ(bool enabled) {
    g_useReverseZ.store(enabled);
}

}  // namespace config_test
}  // namespace fsr3