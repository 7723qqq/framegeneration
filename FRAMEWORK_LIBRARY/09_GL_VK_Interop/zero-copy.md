# 零拷贝导入

## ZeroCopyImporter

实现 OpenGL 和 Vulkan 之间的零拷贝传输。

### 类结构

```cpp
class ZeroCopyImporter {
public:
    ZeroCopyImporter(std::shared_ptr<VulkanBackend> backend);
    ~ZeroCopyImporter();

    // 创建共享图像
    struct SharedImage {
        GLuint          glTexture;
        VkImage         vkImage;
        VkDeviceMemory  vkMemory;
        GLuint          glMemoryObject;
        HANDLE          win32Handle;
        uint32_t        width;
        uint32_t        height;
        VkFormat        format;
    };

    bool createSharedImage(
        uint32_t width,
        uint32_t height,
        VkFormat format,
        SharedImage* outImage
    );

    // GL → VK 传输
    bool transferGLToVK(
        GLuint glTexture,
        VkImage vkImage,
        VkCommandBuffer cmdBuffer,
        VkSemaphore signalSemaphore,
        VkFence fence
    );

    // VK → GL 传输
    bool transferVKToGL(
        VkImage vkImage,
        GLuint glTexture,
        VkCommandBuffer cmdBuffer,
        VkSemaphore signalSemaphore,
        VkFence fence
    );

    // 布局转换
    bool transitionImage(
        VkCommandBuffer cmdBuffer,
        VkImage image,
        VkImageLayout oldLayout,
        VkImageLayout newLayout
    );

    // 释放
    void destroySharedImage(SharedImage& image);

private:
    std::shared_ptr<VulkanBackend> backend_;
    std::vector<SharedImage> sharedImages_;
    std::mutex mutex_;
};
```

---

## 共享图像创建流程

```
1. GL: glCreateMemoryObjectsEXT() 创建内存对象
2. GL: 分配 GPU 内存
3. GL: glGetMemoryObjectParameterui64vEXT() 获取 Win32 句柄
4. VK: vkCreateImage() 创建外部支持图像
5. VK: vkAllocateMemory() 导入 Win32 句柄
6. VK: vkBindImageMemory() 绑定
7. GL: glTextureStorageMem2DEXT() 绑定到纹理
```

---

## 零拷贝同步流程

```
GL 端:
1. glSignalSemaphoreEXT() 发送信号
2. GPU 内存已准备好

VK 端:
1. vkImportSemaphoreWin32Handle() 导入信号量
2. vkQueueSubmit() 等待信号
3. 执行 FSR 处理

完成后:
1. VK: vkQueueSubmit() 信号完成
2. GL: glWaitSemaphoreEXT() 等待完成
3. GL: 使用纹理
```
