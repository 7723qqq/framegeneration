# 动态描述符池

## DynamicDescriptorPool

动态管理 Vulkan 描述符集的分配器。

### 类结构

```cpp
class DynamicDescriptorPool {
public:
    explicit DynamicDescriptorPool(VkDevice device);
    ~DynamicDescriptorPool();

    bool initialize(
        const std::vector<VkDescriptorPoolSize>& poolSizes,
        uint32_t maxSets
    );

    void shutdown();

    // 分配描述符集
    VkResult allocate(
        VkDescriptorSetLayout layout,
        VkDescriptorSet* outSet
    );

    // 批量分配
    VkResult allocateMultiple(
        const std::vector<VkDescriptorSetLayout>& layouts,
        std::vector<VkDescriptorSet>* outSets
    );

    // 重置池
    void reset();

private:
    VkDevice         device_;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    uint32_t         maxSets_ = 0;
    uint32_t         allocatedSets_ = 0;

    std::mutex       mutex_;
};
```

---

### 使用示例

```cpp
// 创建池
DynamicDescriptorPool pool(device);
pool.initialize({
    {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 100},
    {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 50},
    {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 100}
}, 256);

// 分配描述符集
VkDescriptorSetLayout layout = ...;
VkDescriptorSet set;
VkResult result = pool.allocate(layout, &set);

// 使用后重置
pool.reset();
```
