// fsr_jni_texture_utils_test.cpp
// Unit tests for fsr_jni_texture_utils.cpp and texture_mapper_utils.h
// pure-logic functions:
//   - validateVkImageHandle
//   - vulkanFormatToGLFormat
//   - glFormatToVulkanFormat
//
// Uses a standalone reimplementation (fsr_jni_texture_utils_test_impl.cpp)
// with Vulkan/GL enum value stubs to avoid pulling in real Vulkan headers.
// No JNI, Vulkan, or GL runtime dependencies are required.

#include <gtest/gtest.h>
#include <cstdint>

// ---------- Forward declarations of functions under test ----------
namespace fsr3 {
namespace jni {
namespace texture {

// VkImage and VkDevice are void* in the test impl
bool validateVkImageHandle(void* image, void* device);

}  // namespace texture
}  // namespace jni

namespace interop {
uint32_t vulkanFormatToGLFormat(int32_t format);
int32_t  glFormatToVulkanFormat(uint32_t glFormat);
}  // namespace interop
}  // namespace fsr3

// GL enum values (for assertions)
constexpr uint32_t GL_RGBA8   = 0x8058;
constexpr uint32_t GL_RGBA16F = 0x881A;
constexpr uint32_t GL_RGBA32F = 0x8814;
constexpr uint32_t GL_RG16F   = 0x822A;

// VkFormat values (for assertions)
constexpr int32_t VK_FORMAT_R8G8B8A8_UNORM      = 37;
constexpr int32_t VK_FORMAT_R16G16B16A16_SFLOAT  = 97;
constexpr int32_t VK_FORMAT_R32G32B32A32_SFLOAT  = 109;
constexpr int32_t VK_FORMAT_R16G16_SFLOAT        = 83;
constexpr int32_t VK_FORMAT_R8_UNORM             = 9;
constexpr int32_t VK_FORMAT_D24_UNORM_S8_UINT    = 130;
constexpr int32_t VK_FORMAT_D32_SFLOAT_S8_UINT   = 131;

// ============================================================================
// validateVkImageHandle
// ============================================================================

class ValidateVkImageHandleTest : public ::testing::Test {};

TEST_F(ValidateVkImageHandleTest, AllHandleCombinations) {
    // Both null → fail
    EXPECT_FALSE(fsr3::jni::texture::validateVkImageHandle(nullptr, nullptr));

    // Null image, valid device → fail
    int devSentinel = 1;
    EXPECT_FALSE(fsr3::jni::texture::validateVkImageHandle(nullptr, &devSentinel));

    // Valid image, null device → fail
    int imgSentinel = 2;
    EXPECT_FALSE(fsr3::jni::texture::validateVkImageHandle(&imgSentinel, nullptr));

    // Both valid → succeed
    int d = 3, i = 4;
    EXPECT_TRUE(fsr3::jni::texture::validateVkImageHandle(&i, &d));
}

// ============================================================================
// vulkanFormatToGLFormat
// ============================================================================

class VulkanFormatToGLFormatTest : public ::testing::Test {};

TEST_F(VulkanFormatToGLFormatTest, KnownFormats) {
    // VK_FORMAT_R8G8B8A8_UNORM (37) → GL_RGBA8
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(VK_FORMAT_R8G8B8A8_UNORM), GL_RGBA8);
    // VK_FORMAT_R8G8B8A8_SRGB (43) → GL_RGBA8 (same case arm)
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(43), GL_RGBA8);
    // VK_FORMAT_R16G16B16A16_SFLOAT (97) → GL_RGBA16F
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(VK_FORMAT_R16G16B16A16_SFLOAT), GL_RGBA16F);
    // VK_FORMAT_R32G32B32A32_SFLOAT (109) → GL_RGBA32F
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(VK_FORMAT_R32G32B32A32_SFLOAT), GL_RGBA32F);
    // VK_FORMAT_R16G16_SFLOAT (83) → GL_RG16F
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(VK_FORMAT_R16G16_SFLOAT), GL_RG16F);
}

TEST_F(VulkanFormatToGLFormatTest, UnknownDefaultsToRGBA8) {
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(99999), GL_RGBA8);
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(-1), GL_RGBA8);
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(0), GL_RGBA8);
}

// ============================================================================
// glFormatToVulkanFormat
// ============================================================================

class GLFormatToVulkanFormatTest : public ::testing::Test {};

TEST_F(GLFormatToVulkanFormatTest, KnownFormats) {
    // Standard colour formats
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(GL_RGBA8),   VK_FORMAT_R8G8B8A8_UNORM);
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0x8059), VK_FORMAT_R8G8B8A8_UNORM); // GL_RGB10_A2
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(GL_RGBA16F), VK_FORMAT_R16G16B16A16_SFLOAT);
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(GL_RGBA32F), VK_FORMAT_R32G32B32A32_SFLOAT);
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(GL_RG16F),   VK_FORMAT_R16G16_SFLOAT);
    // Single-channel and depth/stencil formats
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0x8229), VK_FORMAT_R8_UNORM);          // GL_R8
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0x81A6), VK_FORMAT_D24_UNORM_S8_UINT); // GL_DEPTH24_STENCIL8
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0x8CAC), VK_FORMAT_D32_SFLOAT_S8_UINT);// GL_DEPTH32F_STENCIL8
}

TEST_F(GLFormatToVulkanFormatTest, UnknownDefaultsToUNORM) {
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0xDEAD), VK_FORMAT_R8G8B8A8_UNORM);
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0), VK_FORMAT_R8G8B8A8_UNORM);
}

// ============================================================================
// Round-trip consistency (Vk → GL → Vk)
// ============================================================================

class FormatRoundTripTest : public ::testing::Test {};

TEST_F(FormatRoundTripTest, RGBA8RoundTrip) {
    int32_t vk = VK_FORMAT_R8G8B8A8_UNORM;
    uint32_t gl = fsr3::interop::vulkanFormatToGLFormat(vk);
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(gl), vk);
}

TEST_F(FormatRoundTripTest, FloatingPointRoundTrips) {
    // RGBA16F
    int32_t vk16f = VK_FORMAT_R16G16B16A16_SFLOAT;
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(
                  fsr3::interop::vulkanFormatToGLFormat(vk16f)), vk16f);
    // RGBA32F
    int32_t vk32f = VK_FORMAT_R32G32B32A32_SFLOAT;
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(
                  fsr3::interop::vulkanFormatToGLFormat(vk32f)), vk32f);
}

// ============================================================================
// Depth-stencil format conversions
// ============================================================================

class DepthFormatTest : public ::testing::Test {};

TEST_F(DepthFormatTest, DepthStencilConversions) {
    // GL → Vk depth-stencil
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0x81A6), VK_FORMAT_D24_UNORM_S8_UINT);
    EXPECT_EQ(fsr3::interop::glFormatToVulkanFormat(0x8CAC), VK_FORMAT_D32_SFLOAT_S8_UINT);
    // Depth formats are not round-trippable through vulkanFormatToGLFormat
    // (the Vk→GL converter only handles colour formats).
    // VK_FORMAT_D24_UNORM_S8_UINT (130) and VK_FORMAT_D32_SFLOAT_S8_UINT (131)
    // hit the default: case and return GL_RGBA8.
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(VK_FORMAT_D24_UNORM_S8_UINT), GL_RGBA8);
    EXPECT_EQ(fsr3::interop::vulkanFormatToGLFormat(VK_FORMAT_D32_SFLOAT_S8_UINT), GL_RGBA8);
}
