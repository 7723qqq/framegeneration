// fsr_jni_depth_test_impl.cpp
// Lightweight standalone reimplementation of depth buffer utility functions for testing.
// Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production depth buffer utility functions.

#include <cmath>
#include <cstddef>
#include <algorithm>

namespace fsr3 {
namespace depth_test {

static constexpr int VK_FORMAT_D24_UNORM_S8_UINT = 45;
static constexpr int MAX_DEPTH_DIMENSION = 16384;
static constexpr float NEAR_PLANE_MINIMUM = 0.01f;
static constexpr float NEAR_PLANE_TOO_CLOSE_THRESHOLD = 0.01f;
static constexpr float FAR_PLANE_MINIMUM = 0.0f;

// Depth configuration type duplicated from fsr_jni_depth_test.cpp. The impl
// TU previously referenced this type without defining it, so validateDepthConfig
// never compiled.
struct DepthConfig {
    int width;
    int height;
    float nearPlane;
    float farPlane;
    bool depthInverted;
    bool depthInfinite;
    bool useReverseZ;
};

bool isValidDepthPrecision(int depthBufferWidth, int depthBufferHeight) {
    if (depthBufferWidth <= 0 || depthBufferHeight <= 0) return false;
    if (depthBufferWidth > MAX_DEPTH_DIMENSION || depthBufferHeight > MAX_DEPTH_DIMENSION) return false;
    return true;
}

bool isValidDepthFormat(int vkFormat) {
    return vkFormat == VK_FORMAT_D24_UNORM_S8_UINT;
}

bool isValidDepthPlanes(float nearPlane, float farPlane) {
    if (nearPlane <= 0.0f || farPlane <= 0.0f) return false;
    if (nearPlane >= farPlane) return false;
    return true;
}

bool isNearPlaneTooClose(float nearPlane) {
    return nearPlane > 0.0f && nearPlane < NEAR_PLANE_TOO_CLOSE_THRESHOLD;
}

bool isFarPlaneReasonable(float farPlane) {
    return farPlane > FAR_PLANE_MINIMUM;
}

bool shouldInvertDepth(float nearPlane, float farPlane) {
    // If near > far, the depth buffer values are inverted (e.g. Reverse-Z)
    if (nearPlane <= 0.0f || farPlane <= 0.0f) return false;
    return nearPlane > farPlane;
}

bool isReverseZDepth(float nearPlane, float farPlane) {
    return shouldInvertDepth(nearPlane, farPlane);
}

bool validateDepthConfig(const DepthConfig& config) {
    if (!isValidDepthPrecision(config.width, config.height)) return false;

    // near/far ordering is independent of depth inversion: renderers always
    // pass physical near < far. Reverse-Z / inverted depth changes the depth
    // VALUE mapping, not the plane convention (matches ValidReverseZConfig).
    if (config.nearPlane <= 0.0f || config.farPlane <= 0.0f) return false;
    if (config.nearPlane >= config.farPlane) return false;

    return true;
}

}  // namespace depth_test
}  // namespace fsr3