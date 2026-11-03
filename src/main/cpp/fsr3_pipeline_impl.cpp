#include "fsr3_context.h"
#include "fsr3_error_handling.h"
#include "fsr3_vulkan_base.h"
#include <vulkan/vulkan.h>
#include <vector>
#include <cstring>

namespace fsr3 {

static std::vector<uint32_t> GenerateFSR3VertexShader() {
    return {
        0x07230203, 0x00010000, 0x00080001, 0x00000000, 0x00000000, 0x00020000,
        0x00000000, 0x00000000, 0x00030000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x474e4750, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x4e47534f, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000
    };
}

static std::vector<uint32_t> GenerateFSR3FragmentShader() {
    return {
        0x07230203, 0x00010000, 0x00080001, 0x00000000, 0x00000000, 0x00020000,
        0x00000000, 0x00000000, 0x00030000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x474e4750, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x4e47534f, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
        0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000
    };
}

class PipelineImpl {
public:
    static PipelineImpl& getInstance() {
        static PipelineImpl instance;
        return instance;
    }

    bool initialize(VkDevice device, VkRenderPass renderPass) {
        if (initialized_) return true;

        if (device == VK_NULL_HANDLE) {
            FSR3_LOG_ERROR("Invalid device handle");
            return false;
        }

        device_ = device;
        renderPass_ = renderPass;

        if (!createPipelineLayout()) {
            FSR3_LOG_ERROR("Failed to create pipeline layout");
            return false;
        }

        if (!createPipeline()) {
            FSR3_LOG_ERROR("Failed to create pipeline");
            return false;
        }

        initialized_ = true;
        FSR3_LOG_INFO("FSR3 pipeline initialized successfully");
        return true;
    }

    void shutdown() {
        if (!initialized_) return;

        if (pipeline_ != VK_NULL_HANDLE) {
            vkDestroyPipeline(device_, pipeline_, nullptr);
            pipeline_ = VK_NULL_HANDLE;
        }

        if (pipelineLayout_ != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
            pipelineLayout_ = VK_NULL_HANDLE;
        }

        if (vertexShaderModule_ != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device_, vertexShaderModule_, nullptr);
            vertexShaderModule_ = VK_NULL_HANDLE;
        }

        if (fragmentShaderModule_ != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device_, fragmentShaderModule_, nullptr);
            fragmentShaderModule_ = VK_NULL_HANDLE;
        }

        initialized_ = false;
        FSR3_LOG_INFO("FSR3 pipeline shutdown complete");
    }

    bool isInitialized() const {
        return initialized_ && pipeline_ != VK_NULL_HANDLE;
    }

    VkPipeline getPipeline() const { return pipeline_; }
    VkPipelineLayout getPipelineLayout() const { return pipelineLayout_; }

    void bind(VkCommandBuffer cmd) {
        if (pipeline_ != VK_NULL_HANDLE && pipelineLayout_ != VK_NULL_HANDLE) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
        }
    }

private:
    PipelineImpl() = default;
    ~PipelineImpl() { shutdown(); }

    bool createPipelineLayout() {
        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 0;
        layoutInfo.pushConstantRangeCount = 0;

        VkResult result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &pipelineLayout_);
        if (result != VK_SUCCESS) {
            FSR3_LOG_ERROR_FMT("vkCreatePipelineLayout failed: %d", result);
            return false;
        }
        return true;
    }

    bool createPipeline() {
        auto vertexSpirv = GenerateFSR3VertexShader();
        auto fragmentSpirv = GenerateFSR3FragmentShader();

        VkShaderModuleCreateInfo vertInfo{};
        vertInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        vertInfo.codeSize = vertexSpirv.size() * sizeof(uint32_t);
        vertInfo.pCode = vertexSpirv.data();

        VkResult result = vkCreateShaderModule(device_, &vertInfo, nullptr, &vertexShaderModule_);
        if (result != VK_SUCCESS) {
            FSR3_LOG_ERROR_FMT("Failed to create vertex shader module: %d", result);
            return false;
        }

        VkShaderModuleCreateInfo fragInfo{};
        fragInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        fragInfo.codeSize = fragmentSpirv.size() * sizeof(uint32_t);
        fragInfo.pCode = fragmentSpirv.data();

        result = vkCreateShaderModule(device_, &fragInfo, nullptr, &fragmentShaderModule_);
        if (result != VK_SUCCESS) {
            FSR3_LOG_ERROR_FMT("Failed to create fragment shader module: %d", result);
            return false;
        }

        VkPipelineShaderStageCreateInfo shaderStages[2] = {};

        shaderStages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        shaderStages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        shaderStages[0].module = vertexShaderModule_;
        shaderStages[0].pName = "main";

        shaderStages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        shaderStages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        shaderStages[1].module = fragmentShaderModule_;
        shaderStages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
        vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vertexInputInfo.vertexBindingDescriptionCount = 0;
        vertexInputInfo.vertexAttributeDescriptionCount = 0;

        VkPipelineInputAssemblyStateCreateInfo inputAssemblyInfo{};
        inputAssemblyInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssemblyInfo.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        inputAssemblyInfo.primitiveRestartEnable = VK_FALSE;

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = 1.0f;
        viewport.height = 1.0f;
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;

        VkRect2D scissor{};
        scissor.offset = {0, 0};
        scissor.extent = {1, 1};

        VkPipelineViewportStateCreateInfo viewportInfo{};
        viewportInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportInfo.viewportCount = 1;
        viewportInfo.pViewports = &viewport;
        viewportInfo.scissorCount = 1;
        viewportInfo.pScissors = &scissor;

        VkPipelineRasterizationStateCreateInfo rasterizationInfo{};
        rasterizationInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizationInfo.depthClampEnable = VK_FALSE;
        rasterizationInfo.rasterizerDiscardEnable = VK_FALSE;
        rasterizationInfo.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizationInfo.lineWidth = 1.0f;
        rasterizationInfo.cullMode = VK_CULL_MODE_BACK_BIT;
        rasterizationInfo.frontFace = VK_FRONT_FACE_CLOCKWISE;

        VkPipelineMultisampleStateCreateInfo multisampleInfo{};
        multisampleInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampleInfo.sampleShadingEnable = VK_FALSE;
        multisampleInfo.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineColorBlendAttachmentState colorBlendAttachment{};
        colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | 
                                                 VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        colorBlendAttachment.blendEnable = VK_FALSE;

        VkPipelineColorBlendStateCreateInfo colorBlendInfo{};
        colorBlendInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlendInfo.logicOpEnable = VK_FALSE;
        colorBlendInfo.attachmentCount = 1;
        colorBlendInfo.pAttachments = &colorBlendAttachment;

        VkGraphicsPipelineCreateInfo pipelineInfo{};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipelineInfo.stageCount = 2;
        pipelineInfo.pStages = shaderStages;
        pipelineInfo.pVertexInputState = &vertexInputInfo;
        pipelineInfo.pInputAssemblyState = &inputAssemblyInfo;
        pipelineInfo.pViewportState = &viewportInfo;
        pipelineInfo.pRasterizationState = &rasterizationInfo;
        pipelineInfo.pMultisampleState = &multisampleInfo;
        pipelineInfo.pColorBlendState = &colorBlendInfo;
        pipelineInfo.layout = pipelineLayout_;
        pipelineInfo.renderPass = renderPass_;
        pipelineInfo.subpass = 0;

        result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline_);
        if (result != VK_SUCCESS) {
            FSR3_LOG_ERROR_FMT("vkCreateGraphicsPipelines failed: %d", result);
            return false;
        }

        return true;
    }

    VkDevice device_ = VK_NULL_HANDLE;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkShaderModule vertexShaderModule_ = VK_NULL_HANDLE;
    VkShaderModule fragmentShaderModule_ = VK_NULL_HANDLE;
    bool initialized_ = false;
};

void bindFSR3Pipeline(VkCommandBuffer cmd, VkDevice device) {
    auto& pipeline = PipelineImpl::getInstance();
    if (!pipeline.isInitialized()) {
        pipeline.initialize(device, VK_NULL_HANDLE);
    }
    pipeline.bind(cmd);
}

void unbindFSR3Pipeline(VkCommandBuffer cmd) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, VK_NULL_HANDLE);
}

bool isFSR3PipelineInitialized() {
    return PipelineImpl::getInstance().isInitialized();
}

void shutdownFSR3Pipeline() {
    PipelineImpl::getInstance().shutdown();
}

}
