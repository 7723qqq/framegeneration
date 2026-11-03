#ifndef FSR3_VULKAN_INTEROP_NEW_H
#define FSR3_VULKAN_INTEROP_NEW_H

#include <jni.h>
#include <vulkan/vulkan.h>
#include <stdexcept>
#include <vector>
#include <cstring>

namespace framegen {
namespace vulkan {
    class VulkanContext;
}}

class JavaException : public std::exception {
private:
    const char* message;
public:
    JavaException(const char* msg) : message(msg) {}
    const char* what() const noexcept override { return message; }
};

namespace FSR3VulkanInterop {

jobject readVulkanImagePixels(JNIEnv* env, VkImage vkImage, jint width, jint height);
jboolean isVulkanGLSharingSupported(JNIEnv* env);
void SetVulkanContext(framegen::vulkan::VulkanContext* context);
void SetDebugContext(struct FSRDebugContext* context);

}

#endif
