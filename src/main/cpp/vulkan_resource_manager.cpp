#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>

#include <vulkan/vulkan.h>

#include "vulkan_resource_manager.h"
#include "vulkan_context.h"
#include "gl_vulkan_interop.h"
#include "vulkan_error_check.h"
#include "fsr_log.h"
#include "include/gl_constants.h"
#include "include/fsr3_contracts.h"

namespace framegen {
namespace vulkan {

static uint32_t VulkanFormatToGL(VkFormat vkFormat);

void VulkanImage::Destroy(VulkanContext* context) {
    if (!context || !context->IsInitialized()) return;

    VkDevice device = context->GetDevice();

    if (view != VK_NULL_HANDLE) {
        vkDestroyImageView(device, view, nullptr);
        view = VK_NULL_HANDLE;
    }
    if (image != VK_NULL_HANDLE && !sharedWithGL) {
        vkDestroyImage(device, image, nullptr);
        image = VK_NULL_HANDLE;
    }
    if (memory != VK_NULL_HANDLE && !sharedWithGL) {
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
    }

    valid_ = false;
}

void VulkanBuffer::Destroy(VulkanContext* context) {
    if (!context || !context->IsInitialized()) return;

    VkDevice device = context->GetDevice();

    if (buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
    }
    if (memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, memory, nullptr);
        memory = VK_NULL_HANDLE;
    }

    valid_ = false;
}

void VulkanRenderPassResource::Destroy(VulkanContext* context) {
    if (!context || !context->IsInitialized()) return;

    if (renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(context->GetDevice(), renderPass, nullptr);
        renderPass = VK_NULL_HANDLE;
    }

    valid_ = false;
}

void VulkanFramebuffer::Destroy(VulkanContext* context) {
    if (!context || !context->IsInitialized()) return;

    if (framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(context->GetDevice(), framebuffer, nullptr);
        framebuffer = VK_NULL_HANDLE;
    }

    valid_ = false;
}

void VulkanSampler::Destroy(VulkanContext* context) {
    if (!context || !context->IsInitialized()) return;

    if (sampler != VK_NULL_HANDLE) {
        vkDestroySampler(context->GetDevice(), sampler, nullptr);
        sampler = VK_NULL_HANDLE;
    }

    valid_ = false;
}

VulkanResourceManager::VulkanResourceManager() = default;

VulkanResourceManager::~VulkanResourceManager() {
    Cleanup();
}

bool VulkanResourceManager::Initialize(VulkanContext* context) {
    FSR3_EXPECTS_NOT_NULL(context);
    if (!context || !context->IsInitialized()) {
        LOG_ERROR("[VulkanResourceManager] Initialize failed: context is null or not initialized");
        return false;
    }

    context_ = context;
    LOG_INFO("[VulkanResourceManager] Initialized successfully");
    return true;
}

void VulkanResourceManager::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& pair : images_) {
        pair.second->Destroy(context_);
    }
    images_.clear();

    for (auto& pair : buffers_) {
        pair.second->Destroy(context_);
    }
    buffers_.clear();

    for (auto& pair : renderPasses_) {
        pair.second->Destroy(context_);
    }
    renderPasses_.clear();

    for (auto& pair : framebuffers_) {
        pair.second->Destroy(context_);
    }
    framebuffers_.clear();

    for (auto& pair : samplers_) {
        pair.second->Destroy(context_);
    }
    samplers_.clear();

    context_ = nullptr;
    interop_ = nullptr;

    LOG_INFO("[VulkanResourceManager] Cleanup completed");
}

void VulkanResourceManager::SetInteropManager(GLVulkanInterop* interop) {
    interop_ = interop;
}

uint64_t VulkanResourceManager::GenerateHandle() {
    return nextHandle_++;
}

std::shared_ptr<VulkanImage> VulkanResourceManager::CreateImage(const ImageCreateInfo& createInfo) {
    FSR3_EXPECTS_NOT_NULL(context_);
    FSR3_EXPECTS(createInfo.width > 0 && createInfo.height > 0);
    if (!context_ || !context_->IsInitialized()) {
        LOG_ERROR("[VulkanResourceManager] CreateImage failed: context is null or not initialized");
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto image = std::make_shared<VulkanImage>();
    image->handle_ = GenerateHandle();
    image->name_ = createInfo.name;
    image->width = createInfo.width;
    image->height = createInfo.height;
    image->mipLevels = createInfo.mipLevels;
    image->arrayLayers = createInfo.arrayLayers;
    image->format = createInfo.format;
    image->usage = createInfo.usage;
    image->memoryProperties = createInfo.memoryProperties;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = createInfo.imageType;
    imageInfo.extent.width = createInfo.width;
    imageInfo.extent.height = createInfo.height;
    imageInfo.extent.depth = createInfo.depth;
    imageInfo.mipLevels = createInfo.mipLevels;
    imageInfo.arrayLayers = createInfo.arrayLayers;
    imageInfo.format = createInfo.format;
    imageInfo.tiling = createInfo.tiling;
    imageInfo.initialLayout = createInfo.initialLayout;
    imageInfo.usage = createInfo.usage;
    imageInfo.samples = createInfo.samples;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateImage(context_->GetDevice(), &imageInfo, nullptr, &image->image) != VK_SUCCESS) {
        LOG_ERROR("[VulkanResourceManager] vkCreateImage failed for image '%s'", createInfo.name.c_str());
        return nullptr;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(context_->GetDevice(), image->image, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = context_->FindMemoryType(memRequirements.memoryTypeBits, createInfo.memoryProperties);

    if (vkAllocateMemory(context_->GetDevice(), &allocInfo, nullptr, &image->memory) != VK_SUCCESS) {
        LOG_ERROR("[VulkanResourceManager] vkAllocateMemory failed for image '%s'", createInfo.name.c_str());
        vkDestroyImage(context_->GetDevice(), image->image, nullptr);
        return nullptr;
    }

    VkResult result = vkBindImageMemory(context_->GetDevice(), image->image, image->memory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("[VulkanResourceManager] vkBindImageMemory failed for image '%s', error=%d", createInfo.name.c_str(), result);
        vkFreeMemory(context_->GetDevice(), image->memory, nullptr);
        vkDestroyImage(context_->GetDevice(), image->image, nullptr);
        return nullptr;
    }

    if (createInfo.createView) {
        image->view = CreateImageView(image->image, createInfo.format, createInfo.viewAspectFlags,
                                      createInfo.mipLevels, createInfo.arrayLayers);
        if (image->view == VK_NULL_HANDLE) {
            LOG_ERROR("[VulkanResourceManager] CreateImageView failed for image '%s'", createInfo.name.c_str());
            vkFreeMemory(context_->GetDevice(), image->memory, nullptr);
            image->memory = VK_NULL_HANDLE;
            vkDestroyImage(context_->GetDevice(), image->image, nullptr);
            image->image = VK_NULL_HANDLE;
            return nullptr;
        }
    }

    image->valid_ = true;
    images_[image->handle_] = image;

    LOG_INFO("[VulkanResourceManager] Created image '%s' (%dx%d)", createInfo.name.c_str(), createInfo.width, createInfo.height);
    return image;
}

VkImageView VulkanResourceManager::CreateImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags,
                                                   uint32_t mipLevels, uint32_t arrayLayers) {
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = (arrayLayers > 1) ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = aspectFlags;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = arrayLayers;

    VkImageView imageView;
    if (vkCreateImageView(context_->GetDevice(), &viewInfo, nullptr, &imageView) != VK_SUCCESS) {
        LOG_ERROR("[VulkanResourceManager] CreateImageView failed");
        return VK_NULL_HANDLE;
    }

    return imageView;
}

std::shared_ptr<VulkanImage> VulkanResourceManager::ImportGLTexture(GLuint glTexture, uint32_t width, uint32_t height, uint32_t glFormat) {
    FSR3_EXPECTS(glTexture != 0);
    FSR3_EXPECTS(width > 0 && height > 0);
    if (!interop_ || !interop_->IsSupported()) {
        LOG_ERROR("GL-VK interop not supported");
        return nullptr;
    }

    SharedTextureInfo sharedInfo = interop_->CreateSharedTexture(glTexture, width, height, glFormat);

    if (!sharedInfo.sharedWithGL) {
        LOG_ERROR("Failed to share texture with OpenGL");
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto image = std::make_shared<VulkanImage>();
    image->handle_ = GenerateHandle();
    image->glTexture = glTexture;
    image->image = sharedInfo.vkImage;
    image->memory = sharedInfo.vkMemory;
    image->width = width;
    image->height = height;
    image->format = static_cast<VkFormat>(sharedInfo.format);
    image->sharedWithGL = true;
    image->valid_ = true;

    image->view = CreateImageView(image->image, image->format, VK_IMAGE_ASPECT_COLOR_BIT, 1, 1);

    images_[image->handle_] = image;

    LOG_INFO("[IMPORT] GL->VK: GL=%u, Vk=%p (%dx%d)", glTexture, (void*)sharedInfo.vkImage, width, height);
    return image;
}

GLuint VulkanResourceManager::ExportImageToGL(std::shared_ptr<VulkanImage> image) {
    if (!interop_ || !interop_->IsSupported()) {
        LOG_ERROR("GL-VK interop not supported");
        return 0;
    }

    GLuint glTexture = interop_->ExportToGL(image->image, image->memory, image->width, image->height,
                                             VulkanFormatToGL(image->format));

    if (glTexture != 0) {
        image->glTexture = glTexture;
        image->sharedWithGL = true;
        LOG_INFO("[EXPORT] VK->GL: GL=%u", glTexture);
    }

    return glTexture;
}

void VulkanResourceManager::DestroyImage(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = images_.find(handle);
    if (it != images_.end()) {
        it->second->Destroy(context_);
        images_.erase(it);
    }
}

std::shared_ptr<VulkanImage> VulkanResourceManager::GetImage(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = images_.find(handle);
    if (it != images_.end()) {
        return it->second;
    }
    return nullptr;
}

std::shared_ptr<VulkanBuffer> VulkanResourceManager::CreateBuffer(const BufferCreateInfo& createInfo) {
    if (!context_ || !context_->IsInitialized()) {
        LOG_ERROR("CreateBuffer failed: context is null or not initialized");
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto buffer = std::make_shared<VulkanBuffer>();
    buffer->handle_ = GenerateHandle();
    buffer->name_ = createInfo.name;
    buffer->size = createInfo.size;
    buffer->usage = createInfo.usage;
    buffer->memoryProperties = createInfo.memoryProperties;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = createInfo.size;
    bufferInfo.usage = createInfo.usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(context_->GetDevice(), &bufferInfo, nullptr, &buffer->buffer) != VK_SUCCESS) {
        LOG_ERROR("vkCreateBuffer failed for buffer '%s'", createInfo.name.c_str());
        return nullptr;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(context_->GetDevice(), buffer->buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = context_->FindMemoryType(memRequirements.memoryTypeBits, createInfo.memoryProperties);

    if (vkAllocateMemory(context_->GetDevice(), &allocInfo, nullptr, &buffer->memory) != VK_SUCCESS) {
        LOG_ERROR("vkAllocateMemory failed for buffer '%s'", createInfo.name.c_str());
        vkDestroyBuffer(context_->GetDevice(), buffer->buffer, nullptr);
        return nullptr;
    }

    VkResult bufferResult = vkBindBufferMemory(context_->GetDevice(), buffer->buffer, buffer->memory, 0);
    if (bufferResult != VK_SUCCESS) {
        LOG_ERROR("vkBindBufferMemory failed for buffer '%s', error=%d", createInfo.name.c_str(), bufferResult);
        vkFreeMemory(context_->GetDevice(), buffer->memory, nullptr);
        vkDestroyBuffer(context_->GetDevice(), buffer->buffer, nullptr);
        return nullptr;
    }

    if (createInfo.persistentMap && (createInfo.memoryProperties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
        VkResult mapResult = vkMapMemory(context_->GetDevice(), buffer->memory, 0, createInfo.size, 0, &buffer->mappedData);
        if (mapResult != VK_SUCCESS || buffer->mappedData == nullptr) {
            LOG_ERROR("vkMapMemory failed for buffer '%s', error=%d", createInfo.name.c_str(), mapResult);
            buffer->persistentMapped = false;
        } else {
            buffer->persistentMapped = true;
        }
    }

    buffer->valid_ = true;
    buffers_[buffer->handle_] = buffer;

    LOG_INFO("Created buffer '%s' (size=%zu)", createInfo.name.c_str(), createInfo.size);
    return buffer;
}

void VulkanResourceManager::DestroyBuffer(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = buffers_.find(handle);
    if (it != buffers_.end()) {
        it->second->Destroy(context_);
        buffers_.erase(it);
    }
}

std::shared_ptr<VulkanBuffer> VulkanResourceManager::GetBuffer(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = buffers_.find(handle);
    if (it != buffers_.end()) {
        return it->second;
    }
    return nullptr;
}

void* VulkanResourceManager::MapBuffer(uint64_t handle, VkDeviceSize offset, VkDeviceSize size) {
    auto buffer = GetBuffer(handle);
    if (!buffer || !buffer->valid_) return nullptr;

    if (buffer->persistentMapped) {
        return static_cast<char*>(buffer->mappedData) + offset;
    }

    void* data = nullptr;
    if (vkMapMemory(context_->GetDevice(), buffer->memory, offset, size, 0, &data) != VK_SUCCESS) {
        LOG_ERROR("vkMapMemory failed for buffer handle %llu", (unsigned long long)handle);
        return nullptr;
    }

    return data;
}

void VulkanResourceManager::UnmapBuffer(uint64_t handle) {
    auto buffer = GetBuffer(handle);
    if (!buffer || buffer->persistentMapped) return;

    vkUnmapMemory(context_->GetDevice(), buffer->memory);
}

std::shared_ptr<VulkanRenderPassResource> VulkanResourceManager::CreateRenderPass(const RenderPassCreateInfo& createInfo) {
    if (!context_ || !context_->IsInitialized()) {
        LOG_ERROR("CreateRenderPass failed: context is null or not initialized");
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto renderPass = std::make_shared<VulkanRenderPassResource>();
    renderPass->handle_ = GenerateHandle();
    renderPass->name_ = createInfo.name;
    renderPass->attachments = createInfo.attachments;
    renderPass->subpasses = createInfo.subpasses;
    renderPass->dependencies = createInfo.dependencies;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = static_cast<uint32_t>(createInfo.attachments.size());
    renderPassInfo.pAttachments = createInfo.attachments.data();
    renderPassInfo.subpassCount = static_cast<uint32_t>(createInfo.subpasses.size());
    renderPassInfo.pSubpasses = createInfo.subpasses.data();
    renderPassInfo.dependencyCount = static_cast<uint32_t>(createInfo.dependencies.size());
    renderPassInfo.pDependencies = createInfo.dependencies.data();

    if (vkCreateRenderPass(context_->GetDevice(), &renderPassInfo, nullptr, &renderPass->renderPass) != VK_SUCCESS) {
        LOG_ERROR("vkCreateRenderPass failed for render pass '%s'", createInfo.name.c_str());
        return nullptr;
    }

    renderPass->valid_ = true;
    renderPasses_[renderPass->handle_] = renderPass;

    LOG_INFO("Created render pass '%s'", createInfo.name.c_str());
    return renderPass;
}

void VulkanResourceManager::DestroyRenderPass(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = renderPasses_.find(handle);
    if (it != renderPasses_.end()) {
        it->second->Destroy(context_);
        renderPasses_.erase(it);
    }
}

std::shared_ptr<VulkanRenderPassResource> VulkanResourceManager::GetRenderPass(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = renderPasses_.find(handle);
    if (it != renderPasses_.end()) {
        return it->second;
    }
    return nullptr;
}

std::shared_ptr<VulkanFramebuffer> VulkanResourceManager::CreateFramebuffer(const FramebufferCreateInfo& createInfo) {
    if (!context_ || !context_->IsInitialized()) {
        LOG_ERROR("CreateFramebuffer failed: context is null or not initialized");
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto framebuffer = std::make_shared<VulkanFramebuffer>();
    framebuffer->handle_ = GenerateHandle();
    framebuffer->name_ = createInfo.name;
    framebuffer->renderPass = createInfo.renderPass;
    framebuffer->attachments = createInfo.attachments;
    framebuffer->width = createInfo.width;
    framebuffer->height = createInfo.height;
    framebuffer->layers = createInfo.layers;

    VkFramebufferCreateInfo framebufferInfo{};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = createInfo.renderPass;
    framebufferInfo.attachmentCount = static_cast<uint32_t>(createInfo.attachments.size());
    framebufferInfo.pAttachments = createInfo.attachments.data();
    framebufferInfo.width = createInfo.width;
    framebufferInfo.height = createInfo.height;
    framebufferInfo.layers = createInfo.layers;

    if (vkCreateFramebuffer(context_->GetDevice(), &framebufferInfo, nullptr, &framebuffer->framebuffer) != VK_SUCCESS) {
        LOG_ERROR("vkCreateFramebuffer failed for framebuffer '%s'", createInfo.name.c_str());
        return nullptr;
    }

    framebuffer->valid_ = true;
    framebuffers_[framebuffer->handle_] = framebuffer;

    LOG_INFO("Created framebuffer '%s' (%dx%d)", createInfo.name.c_str(), createInfo.width, createInfo.height);
    return framebuffer;
}

void VulkanResourceManager::DestroyFramebuffer(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = framebuffers_.find(handle);
    if (it != framebuffers_.end()) {
        it->second->Destroy(context_);
        framebuffers_.erase(it);
    }
}

std::shared_ptr<VulkanFramebuffer> VulkanResourceManager::GetFramebuffer(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = framebuffers_.find(handle);
    if (it != framebuffers_.end()) {
        return it->second;
    }
    return nullptr;
}

std::shared_ptr<VulkanSampler> VulkanResourceManager::CreateSampler(const SamplerCreateInfo& createInfo) {
    if (!context_ || !context_->IsInitialized()) {
        LOG_ERROR("CreateSampler failed: context is null or not initialized");
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto sampler = std::make_shared<VulkanSampler>();
    sampler->handle_ = GenerateHandle();
    sampler->name_ = createInfo.name;
    sampler->magFilter = createInfo.magFilter;
    sampler->minFilter = createInfo.minFilter;
    sampler->mipmapMode = createInfo.mipmapMode;
    sampler->addressModeU = createInfo.addressModeU;
    sampler->addressModeV = createInfo.addressModeV;
    sampler->addressModeW = createInfo.addressModeW;

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = createInfo.magFilter;
    samplerInfo.minFilter = createInfo.minFilter;
    samplerInfo.mipmapMode = createInfo.mipmapMode;
    samplerInfo.addressModeU = createInfo.addressModeU;
    samplerInfo.addressModeV = createInfo.addressModeV;
    samplerInfo.addressModeW = createInfo.addressModeW;
    samplerInfo.mipLodBias = createInfo.mipLodBias;
    samplerInfo.anisotropyEnable = createInfo.anisotropyEnable;
    samplerInfo.maxAnisotropy = createInfo.maxAnisotropy;
    samplerInfo.compareEnable = createInfo.compareEnable;
    samplerInfo.compareOp = createInfo.compareOp;
    samplerInfo.minLod = createInfo.minLod;
    samplerInfo.maxLod = createInfo.maxLod;
    samplerInfo.borderColor = createInfo.borderColor;
    samplerInfo.unnormalizedCoordinates = createInfo.unnormalizedCoordinates;

    if (vkCreateSampler(context_->GetDevice(), &samplerInfo, nullptr, &sampler->sampler) != VK_SUCCESS) {
        LOG_ERROR("vkCreateSampler failed for sampler '%s'", createInfo.name.c_str());
        return nullptr;
    }

    sampler->valid_ = true;
    samplers_[sampler->handle_] = sampler;

    LOG_INFO("Created sampler '%s'", createInfo.name.c_str());
    return sampler;
}

void VulkanResourceManager::DestroySampler(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = samplers_.find(handle);
    if (it != samplers_.end()) {
        it->second->Destroy(context_);
        samplers_.erase(it);
    }
}

std::shared_ptr<VulkanSampler> VulkanResourceManager::GetSampler(uint64_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = samplers_.find(handle);
    if (it != samplers_.end()) {
        return it->second;
    }
    return nullptr;
}

void VulkanResourceManager::TransitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                                                  uint32_t mipLevels, uint32_t arrayLayers) {
    if (!context_ || !context_->IsInitialized()) return;

    VkCommandBuffer cmdBuffer = context_->CreateCommandBuffer();

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult vkResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("[VulkanResourceManager] Failed to begin command buffer: %d", vkResult);
        context_->SubmitCommandBuffer(cmdBuffer);
        context_->WaitIdle();
        vkFreeCommandBuffers(context_->GetDevice(), context_->GetCommandPool(), 1, &cmdBuffer);
        return;
    }

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = mipLevels;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = arrayLayers;

    VkPipelineStageFlags sourceStage;
    VkPipelineStageFlags destinationStage;

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = 0;
        sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    }

    vkCmdPipelineBarrier(cmdBuffer, sourceStage, destinationStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    vkResult = vkEndCommandBuffer(cmdBuffer);
    if (vkResult != VK_SUCCESS) {
        LOG_ERROR("[VulkanResourceManager] Failed to end command buffer: %d", vkResult);
        vkFreeCommandBuffers(context_->GetDevice(), context_->GetCommandPool(), 1, &cmdBuffer);
        return;
    }

    context_->SubmitCommandBuffer(cmdBuffer);
    context_->WaitIdle();

    vkFreeCommandBuffers(context_->GetDevice(), context_->GetCommandPool(), 1, &cmdBuffer);
}

void VulkanResourceManager::GetStats(uint32_t& imageCount, uint32_t& bufferCount, uint32_t& renderPassCount,
                                     uint32_t& framebufferCount, uint32_t& samplerCount) {
    std::lock_guard<std::mutex> lock(mutex_);

    imageCount = static_cast<uint32_t>(images_.size());
    bufferCount = static_cast<uint32_t>(buffers_.size());
    renderPassCount = static_cast<uint32_t>(renderPasses_.size());
    framebufferCount = static_cast<uint32_t>(framebuffers_.size());
    samplerCount = static_cast<uint32_t>(samplers_.size());
}

void VulkanResourceManager::CleanupUnusedResources() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto it = images_.begin(); it != images_.end();) {
        if (!it->second->IsValid()) {
            it->second->Destroy(context_);
            it = images_.erase(it);
        } else {
            ++it;
        }
    }

    for (auto it = buffers_.begin(); it != buffers_.end();) {
        if (!it->second->IsValid()) {
            it->second->Destroy(context_);
            it = buffers_.erase(it);
        } else {
            ++it;
        }
    }
}

static VkFormat GLFormatToVulkan(uint32_t glFormat) {
    switch (glFormat) {
        case GL_RGBA8: 
            return VK_FORMAT_R8G8B8A8_UNORM;
        case GL_RGBA16F: 
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case GL_RGBA32F: 
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case GL_RG16F:
            return VK_FORMAT_R16G16_SFLOAT;
        default:
            return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

static uint32_t VulkanFormatToGL(VkFormat vkFormat) {
    switch (vkFormat) {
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

}
}
