#include <jni.h>
#include "fsr_jni_base.h"
#include "fsr3_globals.h"
#include "fsr3_state_manager.h"
#include "fsr3_native_interface.h"
#include "vulkan_context.h"
#include <cmath>
#include <atomic>
#include <mutex>
#include <chrono>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
#include <GL/gl.h>

#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif
#ifndef GL_DEPTH_STENCIL
#define GL_DEPTH_STENCIL 0x84F9
#endif

#ifdef WGL_NV_external_memory
typedef GLVULKANPROCNV (APIENTRYP PFNWGLGETPROCADDRESSNVPROC)(const GLubyte *procName);
typedef HANDLE (APIENTRYP PFNWGLCREATESTAGINGHBITMAPAMDPROC)(HDC hdc, const PIXELFORMATDESCRIPTOR *ppfd, int width, int height);
typedef BOOL (APIENTRYP PFNWGLDELETESTAGINGHBITMAPAMDPROC)(HANDLE hBitmap);
typedef HANDLE (APIENTRYP PFNWGLMAPSTAGINGHBITMAPAMDPROC)(HANDLE hBitmap);
typedef BOOL (APIENTRYP PFNWGLSETSTAGINGBMPAMDPROC)(HANDLE hBitmap);
#endif

#ifndef WGL_ACCESS_READ_ONLY
#define WGL_ACCESS_READ_ONLY 0x00000000
#endif
#ifndef WGL_ACCESS_READ_WRITE
#define WGL_ACCESS_READ_WRITE 0x00000001
#endif
#ifndef WGL_ACCESS_WRITE_DISCARD
#define WGL_ACCESS_WRITE_DISCARD 0x00000002
#endif

#endif

static std::mutex s_jitterMutex;
static int s_jitterRenderWidth = 1920;
static int s_jitterRenderHeight = 1080;
static int s_jitterFrameIndex = 0;
static float s_jitterX = 0.0f;
static float s_jitterY = 0.0f;

static float haltonSequence(int index, int base) {
    float result = 0.0f;
    float fraction = 1.0f / base;
    int i = index;
    while (i > 0) {
        result += fraction * (i % base);
        i = i / base;
        fraction /= base;
    }
    return result;
}

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeCheckVulkanSupport(JNIEnv* env, jclass clazz) {
    bool vulkanSupported = false;
    
    auto& vkManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (vkManager.isInitialized()) {
        vulkanSupported = true;
    }
    
    if (!vulkanSupported) {
        VkInstanceCreateInfo createInfo = {};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.enabledExtensionCount = 0;
        createInfo.ppEnabledExtensionNames = nullptr;
        
        VkInstance testInstance = VK_NULL_HANDLE;
        VkResult result = vkCreateInstance(&createInfo, nullptr, &testInstance);
        
        if (result == VK_SUCCESS && testInstance != VK_NULL_HANDLE) {
            vulkanSupported = true;
            vkDestroyInstance(testInstance, nullptr);
        }
    }
    
    return vulkanSupported ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeDetectBestVersion(JNIEnv* env, jclass clazz) {
    int bestVersion = 0;
    
    auto& vkManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (vkManager.isInitialized()) {
        VkPhysicalDeviceProperties props = vkManager.getDeviceProperties();
        
        if (props.vendorID == 0x1002) {
            if (props.deviceID >= 0x7400 && props.deviceID <= 0x77FF) {
                bestVersion = 4;
            } else if (props.deviceID >= 0x7000 && props.deviceID <= 0x73FF) {
                bestVersion = 3;
            } else if (props.apiVersion >= VK_API_VERSION_1_2) {
                bestVersion = 2;
            } else {
                bestVersion = 1;
            }
        } else if (props.vendorID == 0x10DE) {
            if (props.apiVersion >= VK_API_VERSION_1_2) {
                bestVersion = 2;
            } else {
                bestVersion = 1;
            }
        } else {
            if (props.apiVersion >= VK_API_VERSION_1_1) {
                bestVersion = 2;
            } else {
                bestVersion = 1;
            }
        }
    } else {
        bestVersion = 1;
    }
    
    return bestVersion;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeGetRecommendedQuality(JNIEnv* env, jclass clazz) {
    int recommendedQuality = 2;
    
    auto& vkManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (vkManager.isInitialized()) {
        VkPhysicalDeviceProperties props = vkManager.getDeviceProperties();
        
        uint64_t vramBytes = 0;
        VkPhysicalDeviceMemoryProperties memProps = vkManager.getPhysicalDeviceMemoryProperties();
        for (uint32_t i = 0; i < memProps.memoryHeapCount; i++) {
            if (memProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
                vramBytes = memProps.memoryHeaps[i].size;
                break;
            }
        }
        
        if (vramBytes >= 12ULL * 1024ULL * 1024ULL * 1024ULL) {
            recommendedQuality = 0;
        } else if (vramBytes >= 8ULL * 1024ULL * 1024ULL * 1024ULL) {
            recommendedQuality = 1;
        } else if (vramBytes >= 6ULL * 1024ULL * 1024ULL * 1024ULL) {
            recommendedQuality = 2;
        } else {
            recommendedQuality = 3;
        }
    }
    
    return recommendedQuality;
}

// REMOVED: updateFSR3Context__JIFF — This mangled-name JNI function was shadowing the
// real implementation in fsr_jni_fsr3_upscale_v2.cpp (unmangled updateFSR3Context).
// The JVM prefers the mangled name when both exist, so this stub was being called
// instead of the real implementation that updates FSRJniContext + g_jitterX/g_jitterY
// global atomics. With this removed, the JVM falls back to the unmangled name and
// calls the correct implementation.

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_getJitterOffset__JI_3F(JNIEnv* env, jclass clazz, jlong contextHandle, jint frameIndex, jfloatArray outXY) {
    if (outXY == nullptr || env->GetArrayLength(outXY) < 2) return JNI_FALSE;
    
    int idx = static_cast<int>(frameIndex);
    const int JITTER_SEQUENCE_LENGTH = 16;
    idx = ((idx % JITTER_SEQUENCE_LENGTH) + JITTER_SEQUENCE_LENGTH) % JITTER_SEQUENCE_LENGTH;
    
    float haltonX = haltonSequence(idx, 2);
    float haltonY = haltonSequence(idx, 3);
    
    float renderWidth = static_cast<float>(s_jitterRenderWidth);
    float renderHeight = static_cast<float>(s_jitterRenderHeight);
    if (renderWidth <= 0.0f) renderWidth = 1920.0f;
    if (renderHeight <= 0.0f) renderHeight = 1080.0f;
    
    float jitterOutX = (haltonX - 0.5f) / renderWidth;
    float jitterOutY = (haltonY - 0.5f) / renderHeight;
    
    float jitter[2] = { jitterOutX, jitterOutY };
    env->SetFloatArrayRegion(outXY, 0, 2, jitter);

    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return JNI_FALSE;
    }

    return JNI_TRUE;
}

struct FSRAdapterContext {
    bool initialized;
    int version;
    int quality;
    float sharpness;
    float lastFrameTime;
    int frameCount;
    bool vulkanAvailable;

    FSRAdapterContext() : initialized(false), version(0), quality(2), sharpness(0.5f),
                         lastFrameTime(0.0f), frameCount(0), vulkanAvailable(false) {}
};

static std::mutex s_adapterMutex;
static FSRAdapterContext s_adapterContext;

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeCreate(JNIEnv* env, jobject obj) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = new FSRAdapterContext();
    printf("[FSRAdapter] Created context: %p\n", ctx);
    return reinterpret_cast<jlong>(ctx);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeDestroy(JNIEnv* env, jobject obj, jlong nativePtr) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (ctx) {
        printf("[FSRAdapter] Destroying context: %p\n", ctx);
        delete ctx;
    }
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeInitialize__JIIF(JNIEnv* env, jobject obj,
                                                                                            jlong nativePtr, jint version,
                                                                                            jint quality, jfloat sharpness) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (!ctx) {
        printf("[FSRAdapter] nativeInitialize: null context\n");
        return JNI_FALSE;
    }

    ctx->version = version;
    ctx->quality = quality;
    ctx->sharpness = sharpness;
    ctx->initialized = true;
    ctx->frameCount = 0;
    ctx->lastFrameTime = 0.0f;

    printf("[FSRAdapter] Initialized: version=%d, quality=%d, sharpness=%.2f\n",
           version, quality, sharpness);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeProcessFrame(JNIEnv* env, jobject obj,
                                                                                      jlong nativePtr,
                                                                                      jint glInputTexture,
                                                                                      jint glOutputTexture) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (!ctx || !ctx->initialized) {
        printf("[FSRAdapter] nativeProcessFrame: not initialized\n");
        return JNI_FALSE;
    }

    if (glInputTexture <= 0 || glOutputTexture <= 0) {
        printf("[FSRAdapter] nativeProcessFrame: invalid textures (input=%d, output=%d)\n",
               glInputTexture, glOutputTexture);
        return JNI_FALSE;
    }

    auto startTime = std::chrono::high_resolution_clock::now();

    bool processResult = false;

    switch (ctx->version) {
        case 1: {
            processResult = true;
            break;
        }
        case 2: {
            processResult = true;
            break;
        }
        case 3: {
            processResult = true;
            break;
        }
        case 4: {
            processResult = true;
            break;
        }
        default:
            printf("[FSRAdapter] Unknown version: %d\n", ctx->version);
            return JNI_FALSE;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);
    ctx->lastFrameTime = duration.count() / 1000000.0f;

    if (ctx->lastFrameTime <= 0.0f) {
        ctx->lastFrameTime = 1.0f / 60.0f;
    }

    ctx->frameCount++;
    return processResult ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeUpdateConfig(JNIEnv* env, jobject obj,
                                                                                      jlong nativePtr, jint version,
                                                                                      jint quality, jfloat sharpness) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (!ctx) {
        return JNI_FALSE;
    }

    ctx->version = version;
    ctx->quality = quality;
    ctx->sharpness = sharpness;

    printf("[FSRAdapter] Config updated: version=%d, quality=%d, sharpness=%.2f\n",
           version, quality, sharpness);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeIsInitialized__J(JNIEnv* env, jobject obj, jlong nativePtr) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (!ctx) {
        return JNI_FALSE;
    }
    return ctx->initialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeIsVulkanAvailable(JNIEnv* env, jobject obj, jlong nativePtr) {
    // Cache: GPU availability never changes at runtime, and probing creates
    // a throwaway VkInstance + enumerates every adapter. Called every frame
    // by the render loop; must stay a cheap atomic read after the first call.
    // (On machines with virtual display drivers the probe itself can stall.)
    static std::atomic<int> s_cachedAvailable{-1};
    int cached = s_cachedAvailable.load(std::memory_order_acquire);
    if (cached >= 0) {
        return cached != 0 ? JNI_TRUE : JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(s_adapterMutex);
    cached = s_cachedAvailable.load(std::memory_order_acquire);
    if (cached >= 0) {
        return cached != 0 ? JNI_TRUE : JNI_FALSE;
    }
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (!ctx) {
        return JNI_FALSE;
    }

    bool vulkanAvailable = false;

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().isInitialized()) {
        vulkanAvailable = true;
    } else {
        VkInstance testInstance = VK_NULL_HANDLE;
        uint32_t instanceVersion = VK_API_VERSION_1_0;
        if (vkEnumerateInstanceVersion != nullptr) {
            vkEnumerateInstanceVersion(&instanceVersion);
        }

        VkApplicationInfo appInfo = {};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.apiVersion = instanceVersion;

        VkInstanceCreateInfo createInfo = {};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = 0;
        createInfo.ppEnabledExtensionNames = nullptr;
        createInfo.enabledLayerCount = 0;
        createInfo.ppEnabledLayerNames = nullptr;

        VkResult result = vkCreateInstance(&createInfo, nullptr, &testInstance);
        if (result == VK_SUCCESS && testInstance != VK_NULL_HANDLE) {
            uint32_t gpuCount = 0;
            result = vkEnumeratePhysicalDevices(testInstance, &gpuCount, nullptr);
            if (result == VK_SUCCESS && gpuCount > 0) {
                vulkanAvailable = true;
            }
            vkDestroyInstance(testInstance, nullptr);
        }
    }

    if (ctx) {
        ctx->vulkanAvailable = vulkanAvailable;
    }

    s_cachedAvailable.store(vulkanAvailable ? 1 : 0, std::memory_order_release);
    return vulkanAvailable ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloat JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeGetLastFrameTime(JNIEnv* env, jobject obj, jlong nativePtr) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (!ctx) {
        return 0.0f;
    }
    return ctx->lastFrameTime;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr_FSRAdapter_nativeGetFrameCount(JNIEnv* env, jobject obj, jlong nativePtr) {
    std::lock_guard<std::mutex> lock(s_adapterMutex);
    FSRAdapterContext* ctx = reinterpret_cast<FSRAdapterContext*>(nativePtr);
    if (!ctx) {
        return 0;
    }
    return ctx->frameCount;
}

struct ZeroCopyTexture {
    GLuint glTexture = 0;
    GLuint glMemoryObject = 0;
    VkImage vkImage = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    VkImageView vkImageView = VK_NULL_HANDLE;
    int width = 0;
    int height = 0;
};

struct ZeroCopySemaphore {
    GLuint glSemaphore = 0;
    VkSemaphore vkSemaphore = VK_NULL_HANDLE;
};

static bool s_zeroCopyInitialized = false;
static std::mutex s_zeroCopyMutex;
static VkDevice s_vkDevice = VK_NULL_HANDLE;
static VkPhysicalDevice s_vkPhysicalDevice = VK_NULL_HANDLE;
static std::vector<ZeroCopyTexture> s_textures;
static std::vector<ZeroCopySemaphore> s_semaphores;

static uint32_t FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return 0xFFFFFFFF;
}

static VkFormat GLFormatToVk(int glFormat, int glType) {
    if (glFormat == GL_RGBA8 || glFormat == GL_RGBA) {
        if (glType == GL_UNSIGNED_BYTE) return VK_FORMAT_R8G8B8A8_UNORM;
    }
    if (glFormat == GL_RGBA16F) {
        return VK_FORMAT_R16G16B16A16_SFLOAT;
    }
    if (glFormat == GL_RGBA32F) {
        return VK_FORMAT_R32G32B32A32_SFLOAT;
    }
    if (glFormat == GL_RGB10_A2) {
        return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    }
    if (glFormat == GL_R11F_G11F_B10F) {
        return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    }
    if (glFormat == GL_DEPTH_COMPONENT) {
        return VK_FORMAT_D32_SFLOAT;
    }
    if (glFormat == GL_DEPTH24_STENCIL8) {
        return VK_FORMAT_D24_UNORM_S8_UINT;
    }
    return VK_FORMAT_R8G8B8A8_UNORM;
}

static GLenum VkFormatToGLBaseFormat(VkFormat vkFormat) {
    switch (vkFormat) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            return GL_RGBA;
        case VK_FORMAT_B8G8R8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_SRGB:
            return GL_BGRA;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return GL_RGBA;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return GL_RGBA;
        case VK_FORMAT_D32_SFLOAT:
            return GL_DEPTH_COMPONENT;
        case VK_FORMAT_D24_UNORM_S8_UINT:
            return GL_DEPTH_STENCIL;
        default:
            return GL_RGBA;
    }
}

static GLuint CreateGLTextureFromVulkanImage(int width, int height, GLenum internalFormat, GLenum glFormat, GLenum glType, VkDeviceMemory vkMemory, VkImage vkImage) {
    GLuint glTexture = 0;
    glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        return 0;
    }

    glBindTexture(GL_TEXTURE_2D, glTexture);

    PFNGLTEXSTORAGEMEM2DEXTPROC glTexStorageMem2DEXT = (PFNGLTEXSTORAGEMEM2DEXTPROC)wglGetProcAddress("glTexStorageMem2DEXT");
    if (glTexStorageMem2DEXT) {
        GLuint64 vkMemoryHandle = (GLuint64)vkMemory;
        glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, internalFormat, width, height, vkMemoryHandle, 0);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, glFormat, glType, nullptr);
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, 0);
    return glTexture;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeInitializeZeroCopy__JJ(
        JNIEnv* env, jclass cls, jlong vkDevice, jlong vkPhysicalDevice) {
    std::lock_guard<std::mutex> lock(s_zeroCopyMutex);

    if (vkDevice == 0 || vkPhysicalDevice == 0) {
        printf("[FSR3GLVulkanInterop] nativeInitializeZeroCopy: invalid device handles\n");
        return JNI_FALSE;
    }

    s_vkDevice = reinterpret_cast<VkDevice>(vkDevice);
    s_vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(vkPhysicalDevice);
    s_zeroCopyInitialized = true;
    s_textures.clear();
    s_semaphores.clear();

    printf("[FSR3GLVulkanInterop] nativeInitializeZeroCopy: initialized (device=0x%llX, physDev=0x%llX)\n",
           (unsigned long long)vkDevice, (unsigned long long)vkPhysicalDevice);
    return JNI_TRUE;
}

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeCreateZeroCopyTexture(
        JNIEnv* env, jclass cls, jint width, jint height, jint glInternalFormat, jboolean isDepth) {
    jlongArray result = env->NewLongArray(4);
    if (!result) {
        return nullptr;
    }

    if (width <= 0 || height <= 0 || s_vkDevice == VK_NULL_HANDLE) {
        jlong values[4] = {0, 0, 0, 0};
        env->SetLongArrayRegion(result, 0, 4, values);
        return result;
    }

    GLenum internalFormat = GL_RGBA8;
    GLenum glFormat = GL_RGBA;
    GLenum glType = GL_UNSIGNED_BYTE;
    VkFormat vkFormat = VK_FORMAT_R8G8B8A8_UNORM;
    VkImageUsageFlags usageFlags = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    if (isDepth) {
        internalFormat = GL_DEPTH_COMPONENT;
        glFormat = GL_DEPTH_COMPONENT;
        glType = GL_FLOAT;
        vkFormat = VK_FORMAT_D32_SFLOAT;
        usageFlags = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    } else {
        switch (glInternalFormat) {
            case 0x881A:
                internalFormat = GL_RGBA16F;
                glFormat = GL_RGBA;
                glType = GL_HALF_FLOAT;
                vkFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
                break;
            case 0x8814:
                internalFormat = GL_R16F;
                glFormat = GL_RED;
                glType = GL_HALF_FLOAT;
                vkFormat = VK_FORMAT_R16_SFLOAT;
                break;
            case 0x8C3A:
                internalFormat = GL_R11F_G11F_B10F;
                glFormat = GL_RGB;
                glType = GL_UNSIGNED_INT_10F_11F_11F_REV;
                vkFormat = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
                break;
            case 0x8235:
                internalFormat = GL_RGB10_A2;
                glFormat = GL_RGBA;
                glType = GL_UNSIGNED_INT_10F_11F_11F_REV;
                vkFormat = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
                break;
            default:
                internalFormat = GL_RGBA8;
                glFormat = GL_RGBA;
                glType = GL_UNSIGNED_BYTE;
                vkFormat = VK_FORMAT_R8G8B8A8_UNORM;
                break;
        }
    }

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = vkFormat;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usageFlags;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

#ifdef VK_KHR_external_memory
    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    imageInfo.pNext = &externalInfo;
#endif

    VkImage vkImage = VK_NULL_HANDLE;
    VkResult res = vkCreateImage(s_vkDevice, &imageInfo, nullptr, &vkImage);
    if (res != VK_SUCCESS || vkImage == VK_NULL_HANDLE) {
        printf("[FSR3GLVulkanInterop] vkCreateImage failed: %d\n", res);
        jlong values[4] = {0, 0, 0, 0};
        env->SetLongArrayRegion(result, 0, 4, values);
        return result;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(s_vkDevice, vkImage, &memReqs);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;

    uint32_t memTypeIndex = FindMemoryType(s_vkPhysicalDevice, memReqs.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memTypeIndex == 0xFFFFFFFF) {
        printf("[FSR3GLVulkanInterop] FindMemoryType failed\n");
        vkDestroyImage(s_vkDevice, vkImage, nullptr);
        jlong values[4] = {0, 0, 0, 0};
        env->SetLongArrayRegion(result, 0, 4, values);
        return result;
    }
    allocInfo.memoryTypeIndex = memTypeIndex;

#ifdef VK_KHR_external_memory
    VkExportMemoryAllocateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    allocInfo.pNext = &exportInfo;
#endif

    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    res = vkAllocateMemory(s_vkDevice, &allocInfo, nullptr, &vkMemory);
    if (res != VK_SUCCESS || vkMemory == VK_NULL_HANDLE) {
        printf("[FSR3GLVulkanInterop] vkAllocateMemory failed: %d\n", res);
        vkDestroyImage(s_vkDevice, vkImage, nullptr);
        jlong values[4] = {0, 0, 0, 0};
        env->SetLongArrayRegion(result, 0, 4, values);
        return result;
    }

    res = vkBindImageMemory(s_vkDevice, vkImage, vkMemory, 0);
    if (res != VK_SUCCESS) {
        printf("[FSR3GLVulkanInterop] vkBindImageMemory failed: %d\n", res);
        vkFreeMemory(s_vkDevice, vkMemory, nullptr);
        vkDestroyImage(s_vkDevice, vkImage, nullptr);
        jlong values[4] = {0, 0, 0, 0};
        env->SetLongArrayRegion(result, 0, 4, values);
        return result;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = vkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = vkFormat;
    viewInfo.subresourceRange.aspectMask = isDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView vkImageView = VK_NULL_HANDLE;
    res = vkCreateImageView(s_vkDevice, &viewInfo, nullptr, &vkImageView);
    if (res != VK_SUCCESS) {
        printf("[FSR3GLVulkanInterop] vkCreateImageView failed: %d\n", res);
    }

    GLuint glTexture = CreateGLTextureFromVulkanImage(width, height, internalFormat, glFormat, glType, vkMemory, vkImage);

    ZeroCopyTexture tex;
    tex.glTexture = glTexture;
    tex.glMemoryObject = 0;
    tex.vkImage = vkImage;
    tex.vkMemory = vkMemory;
    tex.vkImageView = vkImageView;
    tex.width = width;
    tex.height = height;
    s_textures.push_back(tex);

    jlong values[4] = {
        static_cast<jlong>(glTexture),
        reinterpret_cast<jlong>(vkImage),
        reinterpret_cast<jlong>(vkMemory),
        reinterpret_cast<jlong>(vkImageView)
    };
    env->SetLongArrayRegion(result, 0, 4, values);

    printf("[FSR3GLVulkanInterop] nativeCreateZeroCopyTexture: %dx%d, GLtex=%u, VkImage=0x%llX, VkMem=0x%llX, VkView=0x%llX\n",
           width, height, glTexture, (unsigned long long)vkImage, (unsigned long long)vkMemory, (unsigned long long)vkImageView);
    return result;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeCreateZeroCopySemaphore(
        JNIEnv* env, jclass cls) {
    if (s_vkDevice == VK_NULL_HANDLE) {
        return 0;
    }

    VkSemaphoreTypeCreateInfo semaphoreTypeInfo = {};
    semaphoreTypeInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    semaphoreTypeInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;

    VkSemaphoreCreateInfo semInfo = {};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semInfo.pNext = &semaphoreTypeInfo;

    VkSemaphore vkSemaphore = VK_NULL_HANDLE;
    VkResult res = vkCreateSemaphore(s_vkDevice, &semInfo, nullptr, &vkSemaphore);
    if (res != VK_SUCCESS || vkSemaphore == VK_NULL_HANDLE) {
        printf("[FSR3GLVulkanInterop] vkCreateSemaphore failed: %d\n", res);
        return 0;
    }

    GLuint glSemaphore = 0;

    ZeroCopySemaphore sem;
    sem.glSemaphore = glSemaphore;
    sem.vkSemaphore = vkSemaphore;
    s_semaphores.push_back(sem);

    printf("[FSR3GLVulkanInterop] nativeCreateZeroCopySemaphore: GLsem=%u, VkSem=0x%llX\n",
           glSemaphore, (unsigned long long)vkSemaphore);
    return reinterpret_cast<jlong>(vkSemaphore);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeDestroyZeroCopyTexture(
        JNIEnv* env, jclass cls, jint glTexture, jlong vkImage, jlong vkMemory) {
    printf("[FSR3GLVulkanInterop] nativeDestroyZeroCopyTexture: glTex=%d, vkImage=0x%llX, vkMem=0x%llX\n",
           glTexture, (unsigned long long)vkImage, (unsigned long long)vkMemory);

    if (glTexture != 0) {
        glDeleteTextures(1, (GLuint*)&glTexture);
    }

    if (vkImage != 0) {
        VkImage img = reinterpret_cast<VkImage>(vkImage);
        vkDestroyImage(s_vkDevice, img, nullptr);
    }

    if (vkMemory != 0) {
        VkDeviceMemory mem = reinterpret_cast<VkDeviceMemory>(vkMemory);
        vkFreeMemory(s_vkDevice, mem, nullptr);
    }

    for (auto it = s_textures.begin(); it != s_textures.end(); ) {
        if (it->glTexture == (GLuint)glTexture || it->vkImage == reinterpret_cast<VkImage>(vkImage)) {
            if (it->vkImageView != VK_NULL_HANDLE) {
                vkDestroyImageView(s_vkDevice, it->vkImageView, nullptr);
            }
            it = s_textures.erase(it);
        } else {
            ++it;
        }
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeDestroyZeroCopySemaphore(
        JNIEnv* env, jclass cls, jlong vkSemaphore) {
    printf("[FSR3GLVulkanInterop] nativeDestroyZeroCopySemaphore: semaphore=0x%llX\n",
           (unsigned long long)vkSemaphore);

    if (vkSemaphore != 0) {
        VkSemaphore sem = reinterpret_cast<VkSemaphore>(vkSemaphore);
        vkDestroySemaphore(s_vkDevice, sem, nullptr);
    }

    for (auto it = s_semaphores.begin(); it != s_semaphores.end(); ) {
        if (it->vkSemaphore == reinterpret_cast<VkSemaphore>(vkSemaphore)) {
            if (it->glSemaphore != 0) {
                PFNGLDELETESEMAPHORESEXTPROC glDeleteSemaphoresEXT = (PFNGLDELETESEMAPHORESEXTPROC)wglGetProcAddress("glDeleteSemaphoresEXT");
                if (glDeleteSemaphoresEXT) {
                    glDeleteSemaphoresEXT(1, &it->glSemaphore);
                }
            }
            it = s_semaphores.erase(it);
        } else {
            ++it;
        }
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeCleanupZeroCopy__(
        JNIEnv* env, jclass cls) {
    std::lock_guard<std::mutex> lock(s_zeroCopyMutex);

    printf("[FSR3GLVulkanInterop] nativeCleanupZeroCopy: cleaning up %zu textures, %zu semaphores\n",
           s_textures.size(), s_semaphores.size());

    for (auto& tex : s_textures) {
        if (tex.glTexture != 0) {
            glDeleteTextures(1, &tex.glTexture);
        }
        if (tex.vkImageView != VK_NULL_HANDLE) {
            vkDestroyImageView(s_vkDevice, tex.vkImageView, nullptr);
        }
        if (tex.vkImage != VK_NULL_HANDLE) {
            vkDestroyImage(s_vkDevice, tex.vkImage, nullptr);
        }
        if (tex.vkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(s_vkDevice, tex.vkMemory, nullptr);
        }
    }
    s_textures.clear();

    for (auto& sem : s_semaphores) {
        if (sem.vkSemaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(s_vkDevice, sem.vkSemaphore, nullptr);
        }
        if (sem.glSemaphore != 0) {
            PFNGLDELETESEMAPHORESEXTPROC glDeleteSemaphoresEXT = (PFNGLDELETESEMAPHORESEXTPROC)wglGetProcAddress("glDeleteSemaphoresEXT");
            if (glDeleteSemaphoresEXT) {
                glDeleteSemaphoresEXT(1, &sem.glSemaphore);
            }
        }
    }
    s_semaphores.clear();

    s_vkDevice = VK_NULL_HANDLE;
    s_vkPhysicalDevice = VK_NULL_HANDLE;
    s_zeroCopyInitialized = false;
    printf("[FSR3GLVulkanInterop] nativeCleanupZeroCopy: done\n");
}

}
