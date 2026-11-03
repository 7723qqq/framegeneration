#include "fsr3_integration_manager.h"
#include "fsr3_constants.h"
#include <cstring>
#include <cstdio>

#define FSR3_LOG_ERROR(fmt, ...) fprintf(stderr, "[FSR3Integration ERROR] " fmt "\n", ##__VA_ARGS__)
#define FSR3_LOG_DEBUG(fmt, ...) printf("[FSR3Integration DEBUG] " fmt "\n", ##__VA_ARGS__)

using namespace fsr3::constants;

namespace {
using MotionVectorGenerator = framegen::fsr3::MotionVectorGenerator;
using CameraJitter = fsr3::CameraJitter;
}

bool FSR3IntegrationManager::Initialize(
    uint32_t width,
    uint32_t height,
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkCommandPool commandPool,
    VkQueue graphicsQueue
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_) {
        return true;
    }

    width_ = width;
    height_ = height;
    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    graphicsQueue_ = graphicsQueue;

    depthManager_ = std::make_unique<DepthManager>();

    motionVectorGenerator_ = std::make_unique<MotionVectorGenerator>();
    if (!motionVectorGenerator_->Initialize(width, height, device, physicalDevice, commandPool, graphicsQueue)) {
        return false;
    }

    reactiveMaskGenerator_ = std::make_unique<ReactiveMaskGenerator>();
    if (!reactiveMaskGenerator_->Initialize(width, height, device, physicalDevice, commandPool, graphicsQueue)) {
        return false;
    }

    uiSeparation_ = std::make_unique<UISeparation>();
    if (!uiSeparation_->Initialize(width, height, device, physicalDevice, commandPool, graphicsQueue)) {
        return false;
    }

    std::memset(&depthConfig_, 0, sizeof(depthConfig_));
    depthConfig_.depthInverted = true;
    depthConfig_.infiniteFarPlane = false;
    depthConfig_.nearPlane = fsr3::constants::DEFAULT_NEAR_PLANE;
    depthConfig_.farPlane = fsr3::constants::DEFAULT_FAR_PLANE;
    depthConfig_.confidence = 0.5f;

    initialized_ = true;

    return true;
}

void FSR3IntegrationManager::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        return;
    }

    uiSeparation_.reset();
    reactiveMaskGenerator_.reset();
    motionVectorGenerator_.reset();
    depthManager_.reset();

    initialized_ = false;
}

DepthConfiguration FSR3IntegrationManager::DetectDepthConfiguration(
    const float* depthData,
    uint32_t width,
    uint32_t height
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!depthManager_) {
        return DepthConfiguration{};
    }

    depthConfig_ = DepthManager::AutoDetectDepthConfiguration(depthData, width, height);
    return depthConfig_;
}

DepthConfiguration FSR3IntegrationManager::DetectFromProjectionMatrix(
    const float* projectionMatrix,
    float nearPlane,
    float farPlane
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!depthManager_) {
        return DepthConfiguration{};
    }

    depthConfig_ = DepthManager::DetectFromProjectionMatrix(projectionMatrix, nearPlane, farPlane);
    return depthConfig_;
}

uint32_t FSR3IntegrationManager::GetFSR3DepthFlags() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return DepthManager::ConvertToFSR3Flags(depthConfig_);
}

void FSR3IntegrationManager::UpdateCameraMatrices(
    const float* currentView,
    const float* currentProjection,
    const float* previousView,
    const float* previousProjection
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!motionVectorGenerator_) {
        return;
    }

    motionVectorGenerator_->UpdateMatrices(currentView, currentProjection, previousView, previousProjection);
}

bool FSR3IntegrationManager::GenerateMotionVectors(
    const float* vertexPositions,
    uint32_t vertexCount,
    const float* modelMatrix,
    const float* previousModelMatrix
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!motionVectorGenerator_) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Motion vector generator not initialized");
        return false;
    }

    if (!vertexPositions || vertexCount == 0) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Invalid vertex data (positions=%p, count=%u)", 
                       vertexPositions, vertexCount);
        return false;
    }

    if (!modelMatrix || !previousModelMatrix) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Invalid matrices (model=%p, prevModel=%p)", 
                       modelMatrix, previousModelMatrix);
        return false;
    }

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    if (vkAllocateCommandBuffers(device_, &allocInfo, &commandBuffer) != VK_SUCCESS) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Failed to allocate command buffer");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Failed to begin command buffer");
        vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
        return false;
    }

    if (!motionVectorGenerator_->GenerateMotionVectorsGPU(commandBuffer, modelMatrix, previousModelMatrix)) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Failed to generate motion vectors on GPU");
        VkResult endResult = vkEndCommandBuffer(commandBuffer);
        if (endResult != VK_SUCCESS) {
            FSR3_LOG_ERROR("GenerateMotionVectors: Failed to end command buffer: %d", endResult);
        }
        vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
        return false;
    }

    if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Failed to end command buffer");
        vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
        return false;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;

    VkFence fence;
    if (vkCreateFence(device_, &fenceInfo, nullptr, &fence) != VK_SUCCESS) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Failed to create fence");
        vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
        return false;
    }

    if (vkQueueSubmit(graphicsQueue_, 1, &submitInfo, fence) != VK_SUCCESS) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Failed to submit command buffer");
        vkDestroyFence(device_, fence, nullptr);
        vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
        return false;
    }

    if (vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) {
        FSR3_LOG_ERROR("GenerateMotionVectors: Failed to wait for fence");
        vkDestroyFence(device_, fence, nullptr);
        vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
        return false;
    }

    vkDestroyFence(device_, fence, nullptr);
    vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);

    FSR3_LOG_DEBUG("GenerateMotionVectors: Successfully generated motion vectors via GPU compute shader");
    return true;
}

VkImage FSR3IntegrationManager::GetMotionVectorImage() const {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!motionVectorGenerator_) {
        return VK_NULL_HANDLE;
    }

    return motionVectorGenerator_->GetMotionVectorImage();
}

bool FSR3IntegrationManager::GenerateReactiveMask(
    VkCommandBuffer commandBuffer,
    VkImage depthImage,
    VkImage colorImage,
    VkImage motionVectorsImage
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!reactiveMaskGenerator_) {
        return false;
    }

    return reactiveMaskGenerator_->GenerateReactiveMask(
        commandBuffer,
        depthImage,
        colorImage,
        motionVectorsImage
    );
}

VkImage FSR3IntegrationManager::GetReactiveMaskImage() const {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!reactiveMaskGenerator_) {
        return VK_NULL_HANDLE;
    }

    return reactiveMaskGenerator_->GetReactiveMaskImage();
}

void FSR3IntegrationManager::BeginUICapture(VkCommandBuffer commandBuffer) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!uiSeparation_) {
        return;
    }

    uiSeparation_->BeginUICapture(commandBuffer);
}

void FSR3IntegrationManager::EndUICapture(VkCommandBuffer commandBuffer) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!uiSeparation_) {
        return;
    }

    uiSeparation_->EndUICapture(commandBuffer);
}

bool FSR3IntegrationManager::CompositeUI(
    VkCommandBuffer commandBuffer,
    VkImage sceneImage,
    VkImage outputImage
) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!uiSeparation_) {
        return false;
    }

    return uiSeparation_->CompositeUI(commandBuffer, sceneImage, outputImage);
}

void FSR3IntegrationManager::UpdateJitter(int frameId) {
    std::lock_guard<std::mutex> lock(mutex_);
    frameId_ = static_cast<uint32_t>(frameId);
    CameraJitter::getInstance().update();
}

float FSR3IntegrationManager::GetJitterX() const {
    float jitterX, jitterY;
    CameraJitter::getInstance().getJitter(jitterX, jitterY);
    return jitterX;
}

float FSR3IntegrationManager::GetJitterY() const {
    float jitterX, jitterY;
    CameraJitter::getInstance().getJitter(jitterX, jitterY);
    return jitterY;
}

uint32_t FSR3IntegrationManager::GetJitterFlags() const {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        FSR3_LOG_ERROR("[GetJitterFlags] Not initialized");
        return 0;
    }

    uint32_t flags = 0;

    bool hasJitter = (std::abs(GetJitterX()) > 0.0001f || std::abs(GetJitterY()) > 0.0001f);
    if (hasJitter) {
        flags |= FSR3_JITTER_FLAG_SUBPIXEL;
    }

    if (depthConfig_.depthInverted) {
        flags |= FSR3_JITTER_FLAG_INVERTED_DEPTH;
    }

    if (depthConfig_.infiniteFarPlane) {
        flags |= FSR3_JITTER_FLAG_INFINITE_FAR_PLANE;
    }

    bool hasJitteredProjection = (std::abs(GetJitterX()) > 0.001f || std::abs(GetJitterY()) > 0.001f);
    if (hasJitteredProjection) {
        flags |= FSR3_JITTER_FLAG_JITTERED_PROJECTION;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice_, &props);

    if (props.vendorID == 0x1002) {
        flags |= FSR3_JITTER_FLAG_AMD_GPU;
    } else if (props.vendorID == 0x10DE) {
        flags |= FSR3_JITTER_FLAG_NVIDIA_GPU;
    } else if (props.vendorID == 0x8086) {
        flags |= FSR3_JITTER_FLAG_INTEL_GPU;
    }

    uint32_t jitterPhase = frameId_ % 16;
    flags |= (jitterPhase << 8) & 0x0000FF00;

    FSR3_LOG_DEBUG("[GetJitterFlags] flags=0x%08X (subpixel=%d, depthMode=%d, gpuVendor=0x%X, phase=%u)",
                flags,
                (flags & FSR3_JITTER_FLAG_SUBPIXEL) ? 1 : 0,
                ((flags >> 2) & 0x03),
                props.vendorID,
                jitterPhase);

    return flags;
}
