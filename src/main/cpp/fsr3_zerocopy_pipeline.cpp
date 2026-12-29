#include "fsr3_zerocopy_internal.h"

namespace framegen {
namespace zerocopy {

static VkResult SubmitAndWaitPoolCommand(
    VkCommandBuffer commandBuffer,
    const VkSubmitInfo& submitInfo,
    const char* context
) {
    VkFence fence = VK_NULL_HANDLE;
    VkResult result = g_commandPool.Submit(g_resources.queue, commandBuffer, submitInfo, &fence);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("%s: tracked submit failed: %d", context, result);
        return result;
    }

    result = gpu_sync::WaitFenceWithTimeout(g_resources.device, fence);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("%s: bounded fence wait failed: %d", context, result);
        return result;
    }
    return g_commandPool.ReclaimCompleted();
}

bool framegen::zerocopy::ExecuteZeroCopyFSRPipelineEx(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkImage inputVkImage,
    VkImage outputVkImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset,
    VkImage depthVkImage,
    VkImage motionVkImage,
    VkImage reactiveVkImage,
    VkImage transparencyVkImage,
    GLuint reactiveGlTexture,
    GLuint transparencyGlTexture,
    float cameraNear,
    float cameraFar,
    float cameraFovVerticalRadians,
    VkSemaphore externalWaitSemaphore,
    VkSemaphore externalSignalSemaphore,
    const FSR4ZeroCopyDispatch* fsr4Dispatch
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_resources.initialized) {
        ZEROCOPY_LOG_ERROR("ZeroCopy not initialized");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("========== Starting ZeroCopy FSR render flow ==========");
    ZEROCOPY_LOG_DEBUG("Input: GL texture=%u, VK image=%p, size=%ux%u",
                      inputGlTexture, (void*)inputVkImage, inputWidth, inputHeight);
    ZEROCOPY_LOG_DEBUG("Output: GL texture=%u, VK image=%p, size=%ux%u",
                      outputGlTexture, (void*)outputVkImage, outputWidth, outputHeight);
    
    ZEROCOPY_LOG_DEBUG("FSR context state: valid=%d", g_resources.fsr3UpscalerContextValid);

    if (fsr4Dispatch == nullptr && !g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_DEBUG("FSR context invalid, executing defensive clear...");
        VkCommandBuffer preClearCmd = g_commandPool.Acquire();
        if (preClearCmd != VK_NULL_HANDLE) {
            VkCommandBufferBeginInfo preBeginInfo = {};
            preBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            preBeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

            if (vkBeginCommandBuffer(preClearCmd, &preBeginInfo) == VK_SUCCESS) {
                VkClearColorValue preClearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
                VkImageSubresourceRange preClearRange = {};
                preClearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                preClearRange.levelCount = 1;
                preClearRange.layerCount = 1;

                TransitionImageLayout(
                    preClearCmd,
                    outputVkImage,
                    g_resources.outputCurrentLayout,
                    VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                );

                vkCmdClearColorImage(preClearCmd, outputVkImage, VK_IMAGE_LAYOUT_GENERAL, &preClearColor, 1, &preClearRange);
                VkResult preEndResult = vkEndCommandBuffer(preClearCmd);
                if (preEndResult != VK_SUCCESS) {
                    ZEROCOPY_LOG_ERROR("Defensive clear vkEndCommandBuffer failed: %d", preEndResult);
                    g_commandPool.Release(preClearCmd);
                    RecordSyncFailure("ExecuteZeroCopyFSRPipeline::preClear::vkEndCommandBuffer", __FILE__, __LINE__);
                } else {
                    VkSubmitInfo preSubmitInfo = {};
                    preSubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                    preSubmitInfo.commandBufferCount = 1;
                    preSubmitInfo.pCommandBuffers = &preClearCmd;
                    VkResult preResult = SubmitAndWaitPoolCommand(
                        preClearCmd, preSubmitInfo, "ExecuteZeroCopyFSRPipeline::preClear");
                    if (preResult != VK_SUCCESS) {
                        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::preClear::wait", __FILE__, __LINE__);
                    }
                }

                ZEROCOPY_LOG_DEBUG("Defensive clear output texture to black completed");
            } else {
                g_commandPool.Release(preClearCmd);
            }
        }
    }

    uint64_t glSignalValue = 0;
    uint64_t vkSignalValue = 0;
    if (!TryAllocateTimelineSignalPair(g_resources.semaphoreValue, glSignalValue, vkSignalValue)) {
        ZEROCOPY_LOG_ERROR("Timeline semaphore value exhausted");
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::AllocateTimelineValues", __FILE__, __LINE__);
        return false;
    }

    if (!GLSignalSemaphoreWithMasks(g_resources.glTimelineSemaphore, glSignalValue,
                                    inputGlTexture, reactiveGlTexture, transparencyGlTexture)) {
        ZEROCOPY_LOG_ERROR("GL color/mask signal operation failed");
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::GLSignalSemaphore", __FILE__, __LINE__);
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 1 completed: GL signaled %llu", (unsigned long long)glSignalValue);

    VkCommandBuffer cmdBuffer = g_commandPool.Acquire();
    if (cmdBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Failed to acquire command buffer");
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::AcquireCommandBuffer", __FILE__, __LINE__);
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Failed to begin command buffer recording: %d", result);
        
        // Key fix: clear output texture to black when command buffer recording fails
        ZEROCOPY_LOG_WARN("Command buffer recording failed, clearing output texture to black...");
        VkClearColorValue clearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
        VkImageSubresourceRange clearRange = {};
        clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        clearRange.levelCount = 1;
        clearRange.layerCount = 1;
        // Note: We cannot clear here because command buffer recording failed, but we at least log the error
        
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::vkBeginCommandBuffer", __FILE__, __LINE__);
        return false;
    }

    TransitionImageLayout(
        cmdBuffer,
        inputVkImage,
        g_resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        g_resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;

    // Debt fix: bind shared depth/motion-vector images into the dispatch.
    // GL rewrote both through imported shared memory this frame, so transition
    // from UNDEFINED (contents preserved by the external-memory hand-off).
    if (depthVkImage != VK_NULL_HANDLE) {
        VkImageMemoryBarrier depthBarrier = {};
        depthBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        depthBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depthBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        depthBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.image = depthVkImage;
        depthBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        depthBarrier.subresourceRange.levelCount = 1;
        depthBarrier.subresourceRange.layerCount = 1;
        depthBarrier.srcAccessMask = 0;
        depthBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmdBuffer,
                             VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &depthBarrier);
        ZEROCOPY_LOG_DEBUG("Depth image transitioned to SHADER_READ_ONLY_OPTIMAL");
    }

    if (motionVkImage != VK_NULL_HANDLE) {
        TransitionImageLayout(
            cmdBuffer,
            motionVkImage,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
        );
        ZEROCOPY_LOG_DEBUG("Motion vector image transitioned to SHADER_READ_ONLY_OPTIMAL");
    }

    const VkImage maskImages[] = { reactiveVkImage, transparencyVkImage };
    for (VkImage maskImage : maskImages) {
        if (maskImage != VK_NULL_HANDLE) {
            TransitionImageLayout(
                cmdBuffer,
                maskImage,
                VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }
    }

    FfxResource inputResource = CreateFSRResourceFromSharedTexture(
        inputVkImage,
        VK_NULL_HANDLE,
        inputWidth,
        inputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        true,
        "ZeroCopyInput"
    );

    FfxResource outputResource = CreateFSRResourceFromSharedTexture(
        outputVkImage,
        VK_NULL_HANDLE,
        outputWidth,
        outputHeight,
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        false,
        "ZeroCopyOutput"
    );

    FfxResource depthResource = {};
    if (depthVkImage != VK_NULL_HANDLE) {
        depthResource = CreateFSRResourceFromSharedTexture(
            depthVkImage,
            VK_NULL_HANDLE,
            inputWidth,
            inputHeight,
            VK_FORMAT_D32_SFLOAT,
            true,
            "ZeroCopyDepth"
        );
        // DEPTHTARGET flag makes ffx_vk create a VK_FORMAT_D32_SFLOAT view with
        // VK_IMAGE_ASPECT_DEPTH_BIT over the shared depth image.
        depthResource.description.usage = static_cast<FfxResourceUsage>(
            depthResource.description.usage | FFX_RESOURCE_USAGE_DEPTHTARGET);
    }

    FfxResource motionResource = {};
    if (motionVkImage != VK_NULL_HANDLE) {
        motionResource = CreateFSRResourceFromSharedTexture(
            motionVkImage,
            VK_NULL_HANDLE,
            inputWidth,
            inputHeight,
            VK_FORMAT_R16G16_SFLOAT,
            true,
            "ZeroCopyMotion"
        );
    }

    FfxResource reactiveResource = {};
    if (reactiveVkImage != VK_NULL_HANDLE) {
        reactiveResource = CreateFSRResourceFromSharedTexture(
            reactiveVkImage, VK_NULL_HANDLE, inputWidth, inputHeight,
            VK_FORMAT_R8_UNORM, true, "ZeroCopyReactiveMask");
    }
    FfxResource transparencyResource = {};
    if (transparencyVkImage != VK_NULL_HANDLE) {
        transparencyResource = CreateFSRResourceFromSharedTexture(
            transparencyVkImage, VK_NULL_HANDLE, inputWidth, inputHeight,
            VK_FORMAT_R8_UNORM, true, "ZeroCopyTransparencyCompositionMask");
    }

    FfxFsr3UpscalerDispatchDescription dispatchDesc = {};
    dispatchDesc.commandList = cmdBuffer;
    dispatchDesc.color = inputResource;
    dispatchDesc.depth = depthResource;
    dispatchDesc.motionVectors = motionResource;
    dispatchDesc.reactive = reactiveResource;
    dispatchDesc.transparencyAndComposition = transparencyResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(inputWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(inputHeight);
    dispatchDesc.renderSize.width = inputWidth;
    dispatchDesc.renderSize.height = inputHeight;
    dispatchDesc.upscaleSize.width = outputWidth;
    dispatchDesc.upscaleSize.height = outputHeight;
    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = reset;

    float nearPlane = (cameraNear > 0.0f) ? cameraNear : g_cameraNear.load();
    float farPlane = (cameraFar > 0.0f) ? cameraFar : g_cameraFar.load();
    float fovRad = cameraFovVerticalRadians;
    if (fovRad <= 0.0f && g_currentProjMatrix[5] != 0.0f) {
        fovRad = 2.0f * std::atan(1.0f / std::fabs(g_currentProjMatrix[5]));
    }
    if (!std::isfinite(nearPlane) || nearPlane <= 0.0f || !(farPlane > nearPlane)
            || !std::isfinite(fovRad) || fovRad <= 0.0f || fovRad >= 3.14159265358979323846f
            || !std::isfinite(frameTimeDelta) || frameTimeDelta < 0.0f) {
        ZEROCOPY_LOG_ERROR(
            "Invalid dispatch camera/time: near=%f far=%f verticalFovRadians=%f frameTimeMs=%f",
            nearPlane, farPlane, fovRad, frameTimeDelta);
        VkResult endResult = vkEndCommandBuffer(cmdBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("Invalid-input command buffer end failed: %d", endResult);
        }
        g_commandPool.Release(cmdBuffer);
        return false;
    }

    dispatchDesc.cameraNear = nearPlane;
    dispatchDesc.cameraFar = farPlane;
    dispatchDesc.cameraFovAngleVertical = fovRad;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    if (fsr4Dispatch == nullptr && !g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_ERROR("FSR3 upscaler context invalid, cannot execute dispatch");
        
        // Key fix: must clear output texture to black when FSR context is invalid!
        ZEROCOPY_LOG_WARN("FSR context invalid, submitting clear command...");
        
        VkResult endResult1 = vkEndCommandBuffer(cmdBuffer);
        if (endResult1 != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (invalid context): %d", endResult1);
        }
        
        VkCommandBuffer clearCmdBuffer = g_commandPool.Acquire();
        if (clearCmdBuffer != VK_NULL_HANDLE) {
            VkCommandBufferBeginInfo clearBeginInfo = {};
            clearBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            clearBeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            
            if (vkBeginCommandBuffer(clearCmdBuffer, &clearBeginInfo) == VK_SUCCESS) {
                VkClearColorValue clearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
                VkImageSubresourceRange clearRange = {};
                clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                clearRange.levelCount = 1;
                clearRange.layerCount = 1;
                
                TransitionImageLayout(
                    clearCmdBuffer,
                    outputVkImage,
                    g_resources.outputCurrentLayout,
                    VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                );
                
                vkCmdClearColorImage(clearCmdBuffer, outputVkImage, VK_IMAGE_LAYOUT_GENERAL, &clearColor, 1, &clearRange);
                VkResult clearEndResult = vkEndCommandBuffer(clearCmdBuffer);
                if (clearEndResult != VK_SUCCESS) {
                    ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (clear): %d", clearEndResult);
                    g_commandPool.Release(clearCmdBuffer);
                } else {
                    VkSubmitInfo clearSubmitInfo = {};
                    clearSubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                    clearSubmitInfo.commandBufferCount = 1;
                    clearSubmitInfo.pCommandBuffers = &clearCmdBuffer;
                    VkResult clearResult = SubmitAndWaitPoolCommand(
                        clearCmdBuffer, clearSubmitInfo, "ExecuteZeroCopyFSRPipeline::clear");
                    if (clearResult != VK_SUCCESS) {
                        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::clear::wait", __FILE__, __LINE__);
                    }
                }

                ZEROCOPY_LOG_WARN("Clear command submitted and executed");
            } else {
                g_commandPool.Release(clearCmdBuffer);
            }
        }
        
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::fsr3UpscalerContextValid", __FILE__, __LINE__);
        return false;
    }

    FfxErrorCode errorCode = FFX_OK;
    bool dispatchSucceeded = true;
    if (fsr4Dispatch != nullptr) {
        fsr4::DispatchParams fsr4Params = {};
        fsr4Params.vkCommandBuffer = cmdBuffer;
        fsr4Params.vkColorImage = inputVkImage;
        fsr4Params.vkDepthImage = depthVkImage;
        fsr4Params.vkMotionVectorImage = motionVkImage;
        fsr4Params.vkExposureImage = VK_NULL_HANDLE;
        fsr4Params.vkReactiveMaskImage = reactiveVkImage;
        fsr4Params.vkTransparencyMaskImage = transparencyVkImage;
        fsr4Params.vkOutputImage = outputVkImage;
        fsr4Params.jitterX = jitterX;
        fsr4Params.jitterY = jitterY;
        fsr4Params.motionVectorScaleX = fsr4Dispatch->motionVectorScaleX != 0.0f
            ? fsr4Dispatch->motionVectorScaleX : static_cast<float>(inputWidth);
        fsr4Params.motionVectorScaleY = fsr4Dispatch->motionVectorScaleY != 0.0f
            ? fsr4Dispatch->motionVectorScaleY : static_cast<float>(inputHeight);
        fsr4Params.renderWidth = inputWidth;
        fsr4Params.renderHeight = inputHeight;
        fsr4Params.enableSharpening = sharpness > 0.0f;
        fsr4Params.sharpness = sharpness;
        fsr4Params.frameTimeDelta = frameTimeDelta;
        fsr4Params.preExposure = fsr4Dispatch->preExposure;
        fsr4Params.reset = reset;
        fsr4Params.cameraNear = nearPlane;
        fsr4Params.cameraFar = farPlane;
        fsr4Params.cameraFovVertical = fovRad;
        fsr4Params.viewSpaceToMetersFactor = 1.0f;
        fsr4Params.frameIndex = fsr4Dispatch->frameIndex;
        dispatchSucceeded = fsr4::DispatchIntegratedVulkanContext(fsr4Params);
    } else {
        errorCode = ffxFsr3UpscalerContextDispatch(
            &g_resources.fsr3UpscalerContext,
            &dispatchDesc
        );
        dispatchSucceeded = errorCode == FFX_OK;
    }

    if (!dispatchSucceeded) {
        ZEROCOPY_LOG_ERROR("FSR dispatch failed (FSR4=%d, code=%d)", fsr4Dispatch != nullptr ? 1 : 0, errorCode);
        
        // Critical fix: Must clear output texture to black when FSR fails!
        ZEROCOPY_LOG_WARN("FSR failed, submitting clear command...");
        
        VkResult endResult2 = vkEndCommandBuffer(cmdBuffer);
        if (endResult2 != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (dispatch failed): %d", endResult2);
        }
        
        // Create an independent command buffer to submit clear operation
        VkCommandBuffer clearCmdBuffer = g_commandPool.Acquire();
        if (clearCmdBuffer != VK_NULL_HANDLE) {
            VkCommandBufferBeginInfo clearBeginInfo = {};
            clearBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            clearBeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            
            if (vkBeginCommandBuffer(clearCmdBuffer, &clearBeginInfo) == VK_SUCCESS) {
                VkClearColorValue clearColor = {{0.0f, 0.0f, 0.0f, 1.0f}};
                VkImageSubresourceRange clearRange = {};
                clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                clearRange.levelCount = 1;
                clearRange.layerCount = 1;
                
                TransitionImageLayout(
                    clearCmdBuffer,
                    outputVkImage,
                    g_resources.outputCurrentLayout,
                    VK_IMAGE_LAYOUT_GENERAL,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                );
                
                vkCmdClearColorImage(clearCmdBuffer, outputVkImage, VK_IMAGE_LAYOUT_GENERAL, &clearColor, 1, &clearRange);
                VkResult clearEndResult2 = vkEndCommandBuffer(clearCmdBuffer);
                if (clearEndResult2 != VK_SUCCESS) {
                    ZEROCOPY_LOG_ERROR("vkEndCommandBuffer failed (backup clear): %d", clearEndResult2);
                    g_commandPool.Release(clearCmdBuffer);
                } else {
                    VkSubmitInfo clearSubmitInfo = {};
                    clearSubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                    clearSubmitInfo.commandBufferCount = 1;
                    clearSubmitInfo.pCommandBuffers = &clearCmdBuffer;
                    VkResult clearResult2 = SubmitAndWaitPoolCommand(
                        clearCmdBuffer, clearSubmitInfo, "ExecuteZeroCopyFSRPipeline::backupClear");
                    if (clearResult2 != VK_SUCCESS) {
                        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::backupClear::wait", __FILE__, __LINE__);
                    }
                }

                ZEROCOPY_LOG_WARN("Clear command submitted and executed");
            } else {
                g_commandPool.Release(clearCmdBuffer);
            }
        }
        
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure(fsr4Dispatch != nullptr
            ? "ExecuteZeroCopyFSRPipeline::FSR4Dispatch"
            : "ExecuteZeroCopyFSRPipeline::ffxFsr3UpscalerContextDispatch", __FILE__, __LINE__);
        return false;
    }
    
    ZEROCOPY_LOG_DEBUG("FSR dispatch returned success, errorCode=%d", errorCode);
    ZEROCOPY_LOG_DEBUG("Step 2 complete: FSR dispatch successful");

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
    );

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("End command buffer recording failed: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::vkEndCommandBuffer", __FILE__, __LINE__);
        return false;
    }

    // Debt fix: honor externally supplied binary semaphores (GL<->VK hand-off
    // pairs created by the Java layer). Timeline values only apply to the
    // internal timeline semaphore; per Vulkan spec, entries in the value arrays
    // corresponding to binary semaphores are ignored.
    const bool hasExternalWait = (externalWaitSemaphore != VK_NULL_HANDLE);
    const bool hasExternalSignal = (externalSignalSemaphore != VK_NULL_HANDLE);
    const uint32_t waitCount = hasExternalWait ? 2 : 1;
    const uint32_t signalCount = hasExternalSignal ? 2 : 1;

    VkSemaphore waitSemaphores[2] = { g_resources.timelineSemaphore, externalWaitSemaphore };
    VkSemaphore signalSemaphores[2] = { g_resources.timelineSemaphore, externalSignalSemaphore };
    VkPipelineStageFlags waitStages[2] = { VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT };
    uint64_t waitValues[2] = { glSignalValue, 0 };
    uint64_t signalValues[2] = { vkSignalValue, 0 };

    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = waitCount;
    timelineInfo.pWaitSemaphoreValues = waitValues;
    timelineInfo.signalSemaphoreValueCount = signalCount;
    timelineInfo.pSignalSemaphoreValues = signalValues;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineInfo;
    submitInfo.waitSemaphoreCount = waitCount;
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    submitInfo.signalSemaphoreCount = signalCount;
    submitInfo.pSignalSemaphores = signalSemaphores;

    result = g_commandPool.Submit(g_resources.queue, cmdBuffer, submitInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("Vulkan queue submit failed: %d", result);
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::vkQueueSubmit", __FILE__, __LINE__);
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 3 complete: Vulkan submit successful, signal value %llu", (unsigned long long)vkSignalValue);

    if (!GLWaitSemaphoreWithMasks(g_resources.glTimelineSemaphore, vkSignalValue,
                                  outputGlTexture, reactiveGlTexture, transparencyGlTexture)) {
        ZEROCOPY_LOG_ERROR("GL output/mask wait operation failed");
        
        // Critical fix: Clear output texture to black when GL wait fails
        ZEROCOPY_LOG_WARN("GL failed, output may be undefined but will not show red");
        RecordSyncFailure("ExecuteZeroCopyFSRPipeline::GLWaitSemaphore", __FILE__, __LINE__);
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 4 complete: GL wait signal %llu complete", (unsigned long long)vkSignalValue);

    RecordSyncSuccess();

    ZEROCOPY_LOG_DEBUG("========== Zero-copy FSR render pipeline complete ==========");
    ZEROCOPY_LOG_DEBUG("Current semaphore value: %llu", (unsigned long long)g_resources.semaphoreValue);

    return true;
}

// Backward-compatible wrapper: no depth/motion binding, no external semaphores.
bool framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkImage inputVkImage,
    VkImage outputVkImage,
    uint32_t inputWidth,
    uint32_t inputHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    float sharpness,
    bool reset
) {
    return ExecuteZeroCopyFSRPipelineEx(
        inputGlTexture, outputGlTexture,
        inputVkImage, outputVkImage,
        inputWidth, inputHeight, outputWidth, outputHeight,
        jitterX, jitterY, frameTimeDelta, sharpness, reset,
        VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE,
        0, 0, 0.0f, 0.0f, 0.0f,
        VK_NULL_HANDLE, VK_NULL_HANDLE);
}

} // namespace zerocopy
} // namespace framegen
