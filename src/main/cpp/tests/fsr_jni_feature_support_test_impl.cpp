// fsr_jni_feature_support_test_impl.cpp
// Lightweight standalone reimplementation of feature support query functions
// for unit testing. Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production functions in fsr_jni_query_v2.cpp
// and fsr_jni_core.cpp.
//
// These functions represent the pure-logic portions of the JNI query/support
// layer: feature name matching, quality recommendation from memory size,
// FSR version enumeration, fallback state tracking, and sharpness clamping.

#include <cstdint>
#include <cstring>
#include <string>

namespace fsr3 {
namespace feature_test {

// ============================================================================
// isFeatureSupported - Pure string matching logic
// Mirror of the production function in fsr_jni_query_v2.cpp.
// Returns true for: "frame_generation", "fsr3", "upscaling"
// ============================================================================
bool isFeatureSupported(const char* feature) {
    if (!feature) {
        return false;
    }
    return (strcmp(feature, "frame_generation") == 0 ||
            strcmp(feature, "fsr3") == 0 ||
            strcmp(feature, "upscaling") == 0);
}

// ============================================================================
// getRecommendedQualityFromMemory - Pure memory-based quality recommendation
// Mirror of the quality logic in fsr_jni_query_v2.cpp nativeGetRecommendedQuality.
// Takes VRAM in bytes, returns quality preset index:
//   0 = Ultra (>8GB), 1 = High (>4GB), 2 = Balanced (>2GB), 3 = Performance (<=2GB)
// ============================================================================
int getRecommendedQualityFromMemory(uint64_t totalMemoryBytes) {
    if (totalMemoryBytes > 8ULL * 1024 * 1024 * 1024) {
        return 0;
    } else if (totalMemoryBytes > 4ULL * 1024 * 1024 * 1024) {
        return 1;
    } else if (totalMemoryBytes > 2ULL * 1024 * 1024 * 1024) {
        return 2;
    } else {
        return 3;
    }
}

// ============================================================================
// getSupportedFSRVersions - Returns the list of supported FSR versions.
// The production JNI function returns {1, 2, 3, 4} as a fixed array.
// ============================================================================
int getSupportedFSRVersionCount() {
    return 4;
}

int getSupportedFSRVersionAt(int index) {
    static const int versions[] = {1, 2, 3, 4};
    if (index < 0 || index >= 4) {
        return -1;
    }
    return versions[index];
}

// ============================================================================
// isFallbackActive - Checks if a fallback reason string is non-empty.
// Mirror of the production function in fsr_jni_query_v2.cpp.
// ============================================================================
bool isFallbackActive(const std::string& fallbackReason) {
    return !fallbackReason.empty();
}

// ============================================================================
// clampSharpness - Pure clamping logic
// Mirror of the sharpness clamping in fsr_jni_fsr3_config.cpp.
// Sharpness is clamped to [0.0, 2.0].
// ============================================================================
float clampSharpness(float sharpness) {
    if (sharpness < 0.0f) return 0.0f;
    if (sharpness > 2.0f) return 2.0f;
    return sharpness;
}

// ============================================================================
// clampRenderScale - Pure clamping logic
// Mirror of the render scale clamping in fsr_jni_fsr3_config.cpp.
// Render scale is clamped to [0.5, 1.0].
// ============================================================================
float clampRenderScale(float scale) {
    if (scale < 0.5f) return 0.5f;
    if (scale > 1.0f) return 1.0f;
    return scale;
}

// ============================================================================
// detectBestVersionFromVulkan - Pure version detection logic
// Mirror of the FSR version detection logic in fsr_jni_query_v2.cpp.
// Given Vulkan major and minor version, returns the best FSR version:
//   major>1 (future 2.x) or 1.3+ -> FSR4, 1.2+ -> FSR3, 1.1+ -> FSR2,
//   otherwise -> FSR1
// ============================================================================
int detectBestVersionFromVulkan(uint32_t major, uint32_t minor) {
    if (major > 1 || (major == 1 && minor >= 3)) {
        return 4;
    } else if (major == 1 && minor >= 2) {
        return 3;
    } else if (major == 1 && minor >= 1) {
        return 2;
    }
    return 1;
}

}  // namespace feature_test
}  // namespace fsr3