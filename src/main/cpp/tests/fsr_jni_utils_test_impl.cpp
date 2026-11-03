// fsr_jni_utils_test_impl.cpp
// Lightweight standalone implementation of fsr3::jni utility functions
// for unit testing. Avoids the full fsr_jni_base.h include chain
// (JNI, Vulkan, OpenGL, FidelityFX) so tests can run without JNI/Vulkan SDK.
//
// The implementations MUST be kept in sync with the production versions in
// fsr_jni_utils.cpp.

#include <string>
#include <vector>
#include <unordered_set>
#include <cstring>

namespace fsr3 {
namespace jni {

// -----------------------------------------------------------------------
// initVirtualDevicePatterns - identical to production fsr_jni_utils.cpp
// -----------------------------------------------------------------------

void initVirtualDevicePatterns(std::vector<std::string>& patterns) {
    patterns.push_back("llvmpipe");
    patterns.push_back("Virtual");
    patterns.push_back("VMware");
    patterns.push_back("QXL");
    patterns.push_back("VirtIO");
    patterns.push_back("OrayIdd");
    patterns.push_back("Todesk");
    patterns.push_back("GameViewer");
    patterns.push_back("Sunlogin");
    patterns.push_back("ToDesk");
    patterns.push_back("AnyDesk");
    patterns.push_back("Parsec");
    patterns.push_back("ShadowPC");
    patterns.push_back("Thunderbolt");
    patterns.push_back("Microsoft Hv");
    patterns.push_back("Hyper-V");
    patterns.push_back("KVM");
    patterns.push_back("QEMU");
    patterns.push_back("Bochs");
    patterns.push_back("VirtualBox");
}

// -----------------------------------------------------------------------
// isVirtualDeviceInternal + isVirtualDevice - identical to production
// -----------------------------------------------------------------------

static bool isVirtualDeviceInternal(const char* deviceName) {
    if (!deviceName) {
        return false;
    }

    static const std::unordered_set<std::string> virtualPatterns = {
        "llvmpipe", "Virtual", "VMware", "QXL", "VirtIO",
        "OrayIdd", "Todesk", "GameViewer", "Sunlogin", "ToDesk",
        "AnyDesk", "Parsec", "ShadowPC", "Thunderbolt",
        "Microsoft Hv", "Hyper-V", "KVM", "QEMU", "Bochs", "VirtualBox"
    };

    std::string name(deviceName);
    for (const auto& pattern : virtualPatterns) {
        if (name.find(pattern) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool isVirtualDevice(const char* deviceName) {
    return isVirtualDeviceInternal(deviceName);
}

// -----------------------------------------------------------------------
// checkGLExtension - identical to production (simplified stub)
// -----------------------------------------------------------------------

bool checkGLExtension(const char* extensionName) {
    if (!extensionName) {
        return false;
    }
    // Simplified extension check — always returns true in this stub
    return true;
}

// -----------------------------------------------------------------------
// createTempDirectory - identical to production (stub returns false)
// -----------------------------------------------------------------------

bool createTempDirectory(std::string& /*path*/) {
    return false;
}

// -----------------------------------------------------------------------
// generateUUID - identical to production (stub returns placeholder)
// -----------------------------------------------------------------------

std::string generateUUID() {
    return "00000000-0000-0000-0000-000000000000";
}

}  // namespace jni
}  // namespace fsr3