// fsr_jni_texture_utils_test_impl.cpp
// Lightweight standalone implementations of texture utility functions
// from fsr_jni_texture_utils.cpp and texture_mapper_utils.h for
// unit testing. Avoids pulling in Vulkan, JNI, and OpenGL headers.
//
// The implementations MUST be kept in sync with the production versions
// in fsr_jni_texture_utils.cpp and texture_mapper_utils.h.

#include <cstdint>

// ---------- Vulkan handle type stubs ----------
// VkImage and VkDevice are opaque pointer handles. In production code
// VK_NULL_HANDLE is 0/NULL; we define the same semantics here.
#ifndef VK_NULL_HANDLE
#define VK_NULL_HANDLE nullptr
#endif

using VkImage = void*;
using VkDevice = void*;

// VkFormat enum values (from Vulkan 1.3 spec, vulkan_core.h)
constexpr int32_t VK_FORMAT_R8G8B8A8_UNORM     = 37;
constexpr int32_t VK_FORMAT_R8G8B8A8_SRGB       = 43;
constexpr int32_t VK_FORMAT_R16G16B16A16_SFLOAT = 97;
constexpr int32_t VK_FORMAT_R32G32B32A32_SFLOAT = 109;
constexpr int32_t VK_FORMAT_R16G16_SFLOAT       = 83;
constexpr int32_t VK_FORMAT_R8_UNORM            = 9;
constexpr int32_t VK_FORMAT_D24_UNORM_S8_UINT   = 130;
constexpr int32_t VK_FORMAT_D32_SFLOAT_S8_UINT  = 131;

// GL enum values (from gl.h / glcorearb.h)
constexpr uint32_t GL_RGBA8              = 0x8058;
constexpr uint32_t GL_RGBA16F            = 0x881A;
constexpr uint32_t GL_RGBA32F            = 0x8814;
constexpr uint32_t GL_RG16F              = 0x822A;
constexpr uint32_t GL_RGB10_A2           = 0x8059;
constexpr uint32_t GL_R8                 = 0x8229;
constexpr uint32_t GL_DEPTH24_STENCIL8   = 0x81A6;
constexpr uint32_t GL_DEPTH32F_STENCIL8  = 0x8CAC;

// ---------- Logging macros (suppressed in tests) ----------
#ifndef LOGI
#define LOGI(fmt, ...)  /* test: suppressed */
#endif
#ifndef LOGE
#define LOGE(fmt, ...)  /* test: suppressed */
#endif
#ifndef LOGW
#define LOGW(fmt, ...)  /* test: suppressed */
#endif

// ============================================================================
// validateVkImageHandle — from fsr_jni_texture_utils.cpp
// Character-for-character identical to the production version.
// ============================================================================
namespace fsr3 {
namespace jni {
namespace texture {

bool validateVkImageHandle(VkImage image, VkDevice device) {
    if (image == VK_NULL_HANDLE) {
        LOGW("[validateVkImageHandle] Invalid VK_NULL_HANDLE image");
        return false;
    }
    if (device == VK_NULL_HANDLE) {
        LOGW("[validateVkImageHandle] Invalid VK_NULL_HANDLE device");
        return false;
    }
    return true;
}

}  // namespace texture
}  // namespace jni

// ============================================================================
// vulkanFormatToGLFormat — from texture_mapper_utils.h
// Character-for-character identical to the production version.
// ============================================================================
namespace interop {

uint32_t vulkanFormatToGLFormat(int32_t format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            return GL_RGBA8;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return GL_RGBA16F;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return GL_RGBA32F;
        case VK_FORMAT_R16G16_SFLOAT:
            return GL_RG16F;
        default:
            return GL_RGBA8;
    }
}

// ============================================================================
// glFormatToVulkanFormat — from texture_mapper_utils.h
// Character-for-character identical to the production version.
// ============================================================================
int32_t glFormatToVulkanFormat(uint32_t glFormat) {
    switch (glFormat) {
        case GL_RGBA8:
        case GL_RGB10_A2:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case GL_RGBA16F:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case GL_RGBA32F:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case GL_RG16F:
            return VK_FORMAT_R16G16_SFLOAT;
        case GL_R8:
            return VK_FORMAT_R8_UNORM;
        case GL_DEPTH24_STENCIL8:
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case GL_DEPTH32F_STENCIL8:
            return VK_FORMAT_D32_SFLOAT_S8_UINT;
        default:
            return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

}  // namespace interop
}  // namespace fsr3