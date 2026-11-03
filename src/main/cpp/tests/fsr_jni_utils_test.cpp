// fsr_jni_utils_test.cpp
// Unit tests for fsr_jni_utils.cpp helper functions.
// Tests virtual device detection, GL extension checks, temp directory stubs,
// and UUID generation — all pure-logic paths with no JNI/Vulkan/GL runtime deps.
//
// Forward-declares the fsr3::jni functions to avoid pulling in fsr_jni_base.h
// (which would bring JNI, Vulkan, and GL headers). The actual implementation
// is provided by fsr_jni_utils_test_impl.cpp — a lightweight standalone copy
// of the production functions that must be kept in sync with fsr_jni_utils.cpp.

#include <gtest/gtest.h>
#include <string>
#include <vector>
#include <algorithm>

// Forward-declare functions under test to avoid including fsr_jni_base.h
// (which requires jni.h, vulkan.h, and many other runtime headers).
namespace fsr3 {
namespace jni {
void initVirtualDevicePatterns(std::vector<std::string>& patterns);
bool isVirtualDevice(const char* deviceName);
bool checkGLExtension(const char* extensionName);
bool createTempDirectory(std::string& path);
std::string generateUUID();
}  // namespace jni
}  // namespace fsr3

namespace {

// ============================================================================
// Virtual Device Pattern Initialization
// ============================================================================

class VirtualDevicePatternsTest : public ::testing::Test {
protected:
    void SetUp() override {
        fsr3::jni::initVirtualDevicePatterns(patterns_);
    }

    std::vector<std::string> patterns_;
};

TEST_F(VirtualDevicePatternsTest, Populates20Patterns) {
    // initVirtualDevicePatterns must produce exactly 20 entries
    EXPECT_EQ(patterns_.size(), 20u);
}

TEST_F(VirtualDevicePatternsTest, ContainsRendererPatterns) {
    // Software renderer / VM GPU patterns
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "llvmpipe"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Virtual"), patterns_.end());
}

TEST_F(VirtualDevicePatternsTest, ContainsVMwarePatterns) {
    // Virtualization platforms
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "VMware"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "QXL"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "VirtIO"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "KVM"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "QEMU"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Bochs"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "VirtualBox"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Hyper-V"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Microsoft Hv"), patterns_.end());
}

TEST_F(VirtualDevicePatternsTest, ContainsRemoteDesktopPatterns) {
    // Remote desktop / streaming virtual adapters
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "OrayIdd"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Todesk"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "GameViewer"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Sunlogin"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "ToDesk"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "AnyDesk"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Parsec"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "ShadowPC"), patterns_.end());
    EXPECT_NE(std::find(patterns_.begin(), patterns_.end(), "Thunderbolt"), patterns_.end());
}

TEST_F(VirtualDevicePatternsTest, PatternsAreNotEmpty) {
    for (const auto& p : patterns_) {
        EXPECT_FALSE(p.empty()) << "Pattern should not be empty";
    }
}

// ============================================================================
// Virtual Device Detection (isVirtualDevice)
// ============================================================================

class IsVirtualDeviceTest : public ::testing::Test {};

TEST_F(IsVirtualDeviceTest, NullDeviceNameReturnsFalse) {
    EXPECT_FALSE(fsr3::jni::isVirtualDevice(nullptr));
}

TEST_F(IsVirtualDeviceTest, EmptyStringReturnsFalse) {
    EXPECT_FALSE(fsr3::jni::isVirtualDevice(""));
}

TEST_F(IsVirtualDeviceTest, RealNvidiaGPUReturnsFalse) {
    EXPECT_FALSE(fsr3::jni::isVirtualDevice("NVIDIA GeForce RTX 3060"));
}

TEST_F(IsVirtualDeviceTest, RealAMDGPUReturnsFalse) {
    EXPECT_FALSE(fsr3::jni::isVirtualDevice("AMD Radeon RX 6700 XT"));
}

TEST_F(IsVirtualDeviceTest, RealIntelGPUReturnsFalse) {
    EXPECT_FALSE(fsr3::jni::isVirtualDevice("Intel(R) UHD Graphics 630"));
}

TEST_F(IsVirtualDeviceTest, LlvmpipeIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("llvmpipe (LLVM 15.0.7, 256 bits)"));
}

TEST_F(IsVirtualDeviceTest, VMwareIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("VMware SVGA 3D"));
}

TEST_F(IsVirtualDeviceTest, VirtualBoxIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("VirtualBox Graphics Adapter"));
}

TEST_F(IsVirtualDeviceTest, HyperVIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("Microsoft Hyper-V Video"));
}

TEST_F(IsVirtualDeviceTest, MicrosoftHvIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("Microsoft Hv Display"));
}

TEST_F(IsVirtualDeviceTest, QXLIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("QXL VGA"));
}

TEST_F(IsVirtualDeviceTest, KVMCaseSensitive) {
    // KVM must match exactly as a substring
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("KVM-compatible VGA"));
}

TEST_F(IsVirtualDeviceTest, ParsecIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("Parsec Virtual Display Adapter"));
}

TEST_F(IsVirtualDeviceTest, AnyDeskIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("AnyDesk Virtual Display"));
}

TEST_F(IsVirtualDeviceTest, SunloginIsVirtual) {
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("Sunlogin Virtual Adapter"));
}

TEST_F(IsVirtualDeviceTest, SubstringMatchInMiddle) {
    // "Virtual" appears in many patterns; verify substring matching works
    // regardless of position
    EXPECT_TRUE(fsr3::jni::isVirtualDevice("SomePrefix Virtual Suffix"));
}

TEST_F(IsVirtualDeviceTest, CaseSensitiveMatch) {
    // isVirtualDevice uses std::string::find which is case-sensitive.
    // The pattern "Virtual" should NOT match "virtual" (lowercase)
    EXPECT_FALSE(fsr3::jni::isVirtualDevice("nvidia rtx with virtual"));
}

// ============================================================================
// GL Extension Check
// ============================================================================

class CheckGLExtensionTest : public ::testing::Test {};

TEST_F(CheckGLExtensionTest, NullExtensionReturnsFalse) {
    EXPECT_FALSE(fsr3::jni::checkGLExtension(nullptr));
}

TEST_F(CheckGLExtensionTest, NonNullExtensionReturnsTrue) {
    // Simplified implementation always returns true for non-null
    EXPECT_TRUE(fsr3::jni::checkGLExtension("GL_ARB_framebuffer_object"));
    EXPECT_TRUE(fsr3::jni::checkGLExtension("GL_EXT_debug_marker"));
    EXPECT_TRUE(fsr3::jni::checkGLExtension("any_string"));
}

// ============================================================================
// Temp Directory Creation (stub)
// ============================================================================

class CreateTempDirectoryTest : public ::testing::Test {};

TEST_F(CreateTempDirectoryTest, ReturnsFalseStub) {
    std::string path;
    EXPECT_FALSE(fsr3::jni::createTempDirectory(path));
}

TEST_F(CreateTempDirectoryTest, DoesNotModifyPathOnFailure) {
    std::string path = "original_value";
    fsr3::jni::createTempDirectory(path);
    // The stub returns false without modifying path
    EXPECT_EQ(path, "original_value");
}

// ============================================================================
// UUID Generation (stub)
// ============================================================================

class GenerateUUIDTest : public ::testing::Test {};

TEST_F(GenerateUUIDTest, ReturnsHardcodedUUID) {
    std::string uuid = fsr3::jni::generateUUID();
    EXPECT_EQ(uuid, "00000000-0000-0000-0000-000000000000");
}

TEST_F(GenerateUUIDTest, UUIDHasStandardFormat) {
    std::string uuid = fsr3::jni::generateUUID();
    // UUID v4 format: 8-4-4-4-12 hex digits
    EXPECT_EQ(uuid.length(), 36u);
    EXPECT_EQ(uuid[8], '-');
    EXPECT_EQ(uuid[13], '-');
    EXPECT_EQ(uuid[18], '-');
    EXPECT_EQ(uuid[23], '-');
}

TEST_F(GenerateUUIDTest, Idempotent) {
    std::string first = fsr3::jni::generateUUID();
    std::string second = fsr3::jni::generateUUID();
    EXPECT_EQ(first, second);
}

}  // namespace