# 互操作核心

## GLVKResourceMapper

管理 OpenGL 和 Vulkan 之间的资源共享和传输。

### 完整类定义

```cpp
class GLVKResourceMapper {
public:
    // ===== 生命周期 =====
    GLVKResourceMapper(VulkanBackend* backend);
    ~GLVKResourceMapper();

    bool initialize();
    void shutdown();

    // ===== 导入 (GL → VK) =====
    // 从 OpenGL 纹理导入到 Vulkan
    struct ImportResult {
        VkImage         image;              // Vulkan 图像
        VkDeviceMemory  memory;             // Vulkan 内存
        VkImageLayout   layout;             // 当前布局
        u64             externalHandle;     // 外部句柄
        u32             width;              // 宽度
        u32             height;             // 高度
        VkFormat        format;            // 格式
        bool            success;           // 是否成功
        const char*     error;            // 错误信息

        // 便捷方法
        bool isValid() const { return success && image != VK_NULL_HANDLE; }
        explicit operator bool() const { return isValid(); }
    };

    ImportResult importGLTexture(
        GLuint glTexture,                        // GL 纹理 ID
        GLenum target = GL_TEXTURE_2D,          // 纹理目标
        VkImageUsageFlags usage =                // 用途标志
            VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_STORAGE_BIT,
        VkImageLayout preferredLayout =         // 偏好布局
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    );

    // 批量导入
    std::vector<ImportResult> importGLTextures(
        const std::vector<GLuint>& glTextures,
        GLenum target = GL_TEXTURE_2D
    );

    // ===== 导出 (VK → GL) =====
    // 从 Vulkan 图像导出到 OpenGL
    struct ExportResult {
        GLuint          texture;             // GL 纹理
        GLenum          target;              // 纹理目标
        GLenum          internalFormat;     // 内部格式
        u64             externalHandle;      // 外部句柄
        bool            success;             // 是否成功
        const char*     error;              // 错误信息
    };

    ExportResult exportToGL(
        VkImage vkImage,                    // Vulkan 图像
        VkImageLayout currentLayout =        // 当前布局
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        GLenum target = GL_TEXTURE_2D       // 纹理目标
    );

    // ===== 释放 =====
    // 释放导入的资源
    void releaseImportedResource(u64 handle);
    void releaseImportedResource(VkImage image);

    // 释放导出的资源
    void releaseExportedResource(u64 handle);
    void releaseExportedResource(GLuint texture);

    // 释放所有资源
    void releaseAll();

    // ===== 垃圾回收 =====
    void garbageCollect();
    void setCleanupInterval(u32 frames) { cleanupInterval_ = frames; }

    // ===== 查询 =====
    u64 getImportedCount() const;
    u64 getExportedCount() const;
    size_t getTotalImportedMemory() const;
    size_t getTotalExportedMemory() const;

private:
    // ===== 内部结构 =====
    struct ImportedResource {
        GLuint          glTexture;          // GL 纹理
        VkImage         vkImage;           // VK 图像
        VkDeviceMemory  vkMemory;         // VK 内存
        u32             width;            // 宽度
        u32             height;           // 高度
        VkFormat        format;          // 格式
        u64             handle;          // 句柄
        u64             lastUsedFrame;   // 最后使用帧
        bool            isTransient;     // 是否临时资源
    };

    struct ExportedResource {
        VkImage         vkImage;           // VK 图像
        GLuint          glTexture;         // GL 纹理
        GLenum          internalFormat;    // 内部格式
        u64             handle;           // 句柄
        u64             lastUsedFrame;    // 最后使用帧
    };

    // ===== 内部方法 =====
    u64 generateHandle();

    GLint getGLTextureParam(GLuint texture, GLenum param);
    GLuint getGLMemoryObject(GLuint texture);
    HANDLE getWin32Handle(GLuint memoryObject);

    bool createVkImageFromHandle(
        HANDLE win32Handle,
        u32 width,
        u32 height,
        VkFormat format,
        VkImageUsageFlags usage,
        VkImage* outImage,
        VkDeviceMemory* outMemory
    );

    bool createGLTextureFromHandle(
        HANDLE win32Handle,
        GLenum target,
        GLint levels,
        GLenum internalFormat,
        GLsizei width,
        GLsizei height,
        GLuint* outTexture
    );

    void updateResourceLastUsed(u64 handle);

    // ===== 成员 =====
    VulkanBackend*                    backend_;
    bool                              initialized_ = false;

    std::mutex                        mutex_;
    u64                               nextHandle_{1};

    // 资源缓存
    std::unordered_map<u64, ImportedResource> importedResources_;
    std::unordered_map<u64, ExportedResource> exportedResources_;

    // 句柄映射
    std::unordered_map<VkImage, u64> imageToHandle_;
    std::unordered_map<GLuint, u64>  glTextureToHandle_;

    // 待删除队列
    std::vector<u64>                  pendingDeletion_;

    // 配置
    u32                              cleanupInterval_ = 100;
    u32                              maxCachedResources_ = 64;

    // 统计
    size_t                           totalImportedMemory_ = 0;
    size_t                           totalExportedMemory_ = 0;
};
```

---

## 导入流程详解

### importGLTexture 完整流程

```
1. 参数验证
   │
   ├── 检查 glTexture != 0
   ├── 检查 backend_ != nullptr
   └── 检查 Vulkan 扩展支持

2. 获取 GL 纹理信息
   │
   ├── glBindTexture(target, glTexture)
   ├── glGetTexLevelParameteriv(target, 0, GL_TEXTURE_WIDTH, &width)
   ├── glGetTexLevelParameteriv(target, 0, GL_TEXTURE_HEIGHT, &height)
   ├── glGetTexLevelParameteriv(target, 0, GL_TEXTURE_INTERNAL_FORMAT, &internalFormat)
   └── 转换 GL 格式到 Vulkan 格式 (convertGLFormatToVk)

3. 获取内存对象句柄
   │
   ├── 检查 GL_EXT_memory_object 扩展
   ├── glGetTextureParameteriv(glTexture, GL_TEXTURE_MEMORY_OBJECT_GRAPHICS_BINDING_EXT, &memoryObject)
   ├── glGetMemoryObjectParameterui64vEXT(memoryObject, GL_MEMORY_OBJECT_HANDLE_WIN32_EXT, &handle64)
   └── win32Handle = (HANDLE)handle64

4. 创建 Vulkan 图像
   │
   ├── VkImageCreateInfo 构建
   │   ├── sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO
   │   ├── imageType = VK_IMAGE_TYPE_2D
   │   ├── extent = {width, height, 1}
   │   ├── mipLevels = 1
   │   ├── arrayLayers = 1
   │   ├── format = 转换后的格式
   │   ├── tiling = VK_IMAGE_TILING_OPTIMAL
   │   ├── usage = 传入的 usage
   │   └── sharingMode = VK_SHARING_MODE_EXCLUSIVE
   │
   ├── 添加外部内存支持
   │   └── VkExternalMemoryImageCreateInfo
   │       ├── handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT
   │
   └── vkCreateImage(device_, &imageInfo, nullptr, &image)

5. 分配并导入内存
   │
   ├── vkGetImageMemoryRequirements(device_, image, &memReq)
   ├── VkMemoryAllocateInfo 构建
   │   ├── allocationSize = memReq.size
   │   ├── memoryTypeIndex = findMemoryType(memReq.memoryTypeBits, DEVICE_LOCAL)
   │   └── pNext = &importInfo
   │
   ├── VkImportMemoryWin32HandleInfoKHR importInfo
   │   ├── sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR
   │   ├── handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT
   │   └── handle = win32Handle
   │
   └── vkAllocateMemory(device_, &allocInfo, nullptr, &memory)

6. 绑定图像到内存
   │
   └── vkBindImageMemory(device_, image, memory, 0)

7. 创建图像视图 (可选)
   │
   └── vkCreateImageView(device_, &viewInfo, nullptr, &view)

8. 注册到缓存
   │
   ├── 生成 handle (generateHandle())
   ├── 构建 ImportedResource
   ├── 添加到 importedResources_
   ├── 添加到 imageToHandle_
   └── 更新统计

9. 返回结果
   │
   └── ImportResult { image, memory, layout, handle, ... }
```

---

## 格式转换

### GL 到 Vulkan 格式映射

```cpp
VkFormat GLVKResourceMapper::convertGLFormatToVk(GLenum glFormat) {
    switch (glFormat) {
        // RGBA
        case GL_RGBA8:          return VK_FORMAT_R8G8B8A8_UNORM;
        case GL_RGBA8_SNORM:    return VK_FORMAT_R8G8B8A8_SNORM;
        case GL_RGBA16F:        return VK_FORMAT_R16G16B16A16_SFLOAT;
        case GL_RGBA32F:        return VK_FORMAT_R32G32B32A32_SFLOAT;

        // RGB
        case GL_RGB8:           return VK_FORMAT_R8G8B8_UNORM;
        case GL_RGB16F:         return VK_FORMAT_R16G16B16_SFLOAT;

        // RG
        case GL_RG8:            return VK_FORMAT_R8G8_UNORM;
        case GL_RG16F:           return VK_FORMAT_R16G16_SFLOAT;

        // 单通道
        case GL_R8:             return VK_FORMAT_R8_UNORM;
        case GL_R16F:            return VK_FORMAT_R16_SFLOAT;
        case GL_R32F:            return VK_FORMAT_R32_SFLOAT;

        // 深度
        case GL_DEPTH_COMPONENT24:  return VK_FORMAT_D24_UNORM_S8_UINT;
        case GL_DEPTH_COMPONENT32:  return VK_FORMAT_D32_SFLOAT;
        case GL_DEPTH_COMPONENT32F: return VK_FORMAT_D32_SFLOAT;

        // 深度Stencil
        case GL_DEPTH24_STENCIL8:   return VK_FORMAT_D24_UNORM_S8_UINT;
        case GL_DEPTH32F_STENCIL8:  return VK_FORMAT_D32_SFLOAT_S8_UINT;

        // 默认
        default:                 return VK_FORMAT_R8G8B8A8_UNORM;
    }
}
```

### Vulkan 到 GL 格式映射

```cpp
GLenum GLVKResourceMapper::convertVkFormatToGL(VkFormat vkFormat) {
    switch (vkFormat) {
        case VK_FORMAT_R8G8B8A8_UNORM:     return GL_RGBA8;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return GL_RGBA16F;
        case VK_FORMAT_R32G32B32A32_SFLOAT: return GL_RGBA32F;
        case VK_FORMAT_D24_UNORM_S8_UINT:    return GL_DEPTH24_STENCIL8;
        case VK_FORMAT_D32_SFLOAT:          return GL_DEPTH_COMPONENT32F;
        default:                             return GL_RGBA8;
    }
}
```

---

## 垃圾回收

### 清理策略

```cpp
void GLVKResourceMapper::garbageCollect() {
    std::lock_guard<std::mutex> lock(mutex_);

    u64 currentFrame = getCurrentFrameIndex();

    // 1. 遍历导入资源
    for (auto it = importedResources_.begin(); it != importedResources_.end(); ) {
        const auto& [handle, resource] = *it;

        // 检查是否超过清理间隔
        if (currentFrame > resource.lastUsedFrame + cleanupInterval_) {
            // 删除 Vulkan 资源
            if (resource.vkImage) {
                vkDestroyImage(backend_->getDevice(), resource.vkImage, nullptr);
            }
            if (resource.vkMemory) {
                vkFreeMemory(backend_->getDevice(), resource.vkMemory, nullptr);
            }

            // 更新统计
            totalImportedMemory_ -= getImageSize(resource.width, resource.height, resource.format);

            // 从映射中移除
            imageToHandle_.erase(resource.vkImage);
            it = importedResources_.erase(it);

            LOG_DEBUG("[GL-VK] 清理导入资源: handle={}", handle);
        } else {
            ++it;
        }
    }

    // 2. 遍历导出资源
    for (auto it = exportedResources_.begin(); it != exportedResources_.end(); ) {
        const auto& [handle, resource] = *it;

        if (currentFrame > resource.lastUsedFrame + cleanupInterval_) {
            // 删除 GL 资源
            if (resource.glTexture) {
                glDeleteTextures(1, &resource.glTexture);
            }

            it = exportedResources_.erase(it);
            LOG_DEBUG("[GL-VK] 清理导出资源: handle={}", handle);
        } else {
            ++it;
        }
    }

    // 3. 清理超过最大数量限制
    while (importedResources_.size() > maxCachedResources_) {
        auto it = findLeastRecentlyUsed(importedResources_);
        if (it != importedResources_.end()) {
            // ... 删除资源 ...
        }
    }
}
```

---

## 错误处理

### 错误码

```cpp
enum class InteropError {
    OK = 0,
    INVALID_TEXTURE = 1,         // 无效的 GL 纹理
    INVALID_IMAGE = 2,           // 无效的 VK 图像
    MEMORY_OBJECT_NOT_FOUND = 3, // 找不到内存对象
    HANDLE_NOT_FOUND = 4,       // 找不到句柄
    MEMORY_ALLOCATION_FAILED = 5, // 内存分配失败
    IMPORT_FAILED = 6,           // 导入失败
    EXPORT_FAILED = 7,          // 导出失败
    EXTENSION_NOT_SUPPORTED = 8, // 扩展不支持
    FORMAT_NOT_SUPPORTED = 9,    // 格式不支持
    SYNC_FAILED = 10,           // 同步失败
};
```

### 错误日志

```cpp
#define INTEROP_CHECK_EXT(ext) \
    if (!backend_->hasExtension(ext)) { \
        LOG_ERROR("[GL-VK] 缺少扩展: {}", #ext); \
        return {false, "缺少扩展: " #ext}; \
    }

#define INTEROP_CHECK_HANDLE(handle) \
    if ((handle) == 0 || (handle) == VK_NULL_HANDLE) { \
        LOG_ERROR("[GL-VK] 无效句柄"); \
        return {false, "无效句柄"}; \
    }
```

---

## 使用示例

```cpp
// 初始化
GLVKResourceMapper mapper(vulkanBackend.get());
mapper.initialize();

// ===== 导入 GL 纹理到 Vulkan =====
GLuint glColorTexture = ...;  // Minecraft 的帧缓冲纹理

auto importResult = mapper.importGLTexture(
    glColorTexture,
    GL_TEXTURE_2D,
    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
    VK_IMAGE_LAYOUT_GENERAL
);

if (importResult.success) {
    VkImage vkImage = importResult.image;
    u64 handle = importResult.externalHandle;

    // 使用 Vulkan 图像进行处理
    processWithFSR(vkImage);

    // 保存 handle 以便后续使用或释放
    saveHandle(handle);
} else {
    LOG_ERROR("[GL-VK] 导入失败: {}", importResult.error);
}

// ===== 导出 Vulkan 图像到 GL =====
VkImage processedImage = ...;  // FSR 处理后的图像

auto exportResult = mapper.exportToGL(
    processedImage,
    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
    GL_TEXTURE_2D
);

if (exportResult.success) {
    GLuint glTexture = exportResult.texture;

    // 绑定到 OpenGL 纹理单元并显示
    glBindTexture(GL_TEXTURE_2D, glTexture);
    glDrawArrays(...);
} else {
    LOG_ERROR("[GL-VK] 导出失败: {}", exportResult.error);
}

// ===== 释放资源 =====
mapper.releaseImportedResource(savedHandle);

// ===== 定期垃圾回收 =====
if (frameIndex % 100 == 0) {
    mapper.garbageCollect();
}
```

---

## 同步机制

### 与 GL/VK 同步

```cpp
// 在 GL 端发送信号
void signalGLToVK(GLuint glSemaphore, u64 value) {
    glFlush();  // 确保 GL 操作完成

    GLuint64 handle = getSemaphoreHandle(glSemaphore);
    glSignalSemaphoreEXT(glSemaphore, 0, nullptr, 1, &handle, &value);
}

// 在 VK 端等待
VkSemaphore vkSemaphore = importSemaphoreFromGL(handle);

VkPipelineStageFlags waitStages[] = {
    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
};

VkSubmitInfo submitInfo = {};
submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
submitInfo.waitSemaphoreCount = 1;
submitInfo.pWaitSemaphores = &vkSemaphore;
submitInfo.pWaitDstStageMask = waitStages;
submitInfo.signalSemaphoreCount = 1;
submitInfo.pSignalSemaphores = &vkSignalSemaphore;

vkQueueSubmit(computeQueue, 1, &submitInfo, VK_NULL_HANDLE);
```
