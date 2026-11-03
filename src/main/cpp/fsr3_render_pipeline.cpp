#include "fsr3_render_pipeline.h"
#include "fsr3_vulkan_utils.h"
#include "fsr3_logging.h"
#include "fsr3_manager.h"
#include <cstring>
#include <fstream>
#include <map>

namespace FSR3Vulkan {

using namespace fsr3::vulkan_utils;

RenderPipeline::RenderPipeline(VkDevice device, const std::string& name)
    : m_device(device)
    , m_name(name)
    , m_initialized(false)
    , m_pipeline(VK_NULL_HANDLE)
    , m_layout(VK_NULL_HANDLE) {
}

RenderPipeline::~RenderPipeline() {
    Cleanup();
}

void RenderPipeline::Shutdown() {
    Cleanup();
    m_initialized = false;
}

void RenderPipeline::Cleanup() {
    if (m_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(m_device, m_pipeline, nullptr);
        m_pipeline = VK_NULL_HANDLE;
    }

    if (m_layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(m_device, m_layout, nullptr);
        m_layout = VK_NULL_HANDLE;
    }

    for (auto module : m_shaderModules) {
        if (module != VK_NULL_HANDLE) {
            vkDestroyShaderModule(m_device, module, nullptr);
        }
    }
    m_shaderModules.clear();
}

VkShaderModule RenderPipeline::CreateShaderModule(const std::vector<uint32_t>& spirvCode) {
    if (spirvCode.empty()) {
        LOG_ERROR("RenderPipeline", "Empty SPIR-V code for shader module");
        return VK_NULL_HANDLE;
    }

    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirvCode.size() * sizeof(uint32_t);
    createInfo.pCode = spirvCode.data();

    VkShaderModule shaderModule;
    VkResult result = vkCreateShaderModule(m_device, &createInfo, nullptr, &shaderModule);

    if (result != VK_SUCCESS) {
        LOG_ERROR("RenderPipeline", "Failed to create shader module: " + 
                 std::string(VkResultToString(result)));
        return VK_NULL_HANDLE;
    }

    return shaderModule;
}

bool RenderPipeline::CreatePipelineLayout(const std::vector<VkDescriptorSetLayout>& descriptorSetLayouts) {
    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = static_cast<uint32_t>(descriptorSetLayouts.size());
    layoutInfo.pSetLayouts = descriptorSetLayouts.data();

    VkResult result = vkCreatePipelineLayout(m_device, &layoutInfo, nullptr, &m_layout);

    if (result != VK_SUCCESS) {
        LOG_ERROR("RenderPipeline", "Failed to create pipeline layout: " + 
                 std::string(VkResultToString(result)));
        return false;
    }

    return true;
}

GraphicsPipeline::GraphicsPipeline(VkDevice device, const std::string& name)
    : RenderPipeline(device, name)
    , m_renderPass(VK_NULL_HANDLE) {
}

bool GraphicsPipeline::Initialize(const PipelineDescription& desc) {
    if (desc.type != PipelineType::Graphics) {
        LOG_ERROR("GraphicsPipeline", "Invalid pipeline type");
        return false;
    }

    m_description = desc;

    for (const auto& stage : desc.shaderStages) {
        if (stage.module != VK_NULL_HANDLE) {
            m_shaderModules.push_back(stage.module);
        }
    }

    std::vector<VkDescriptorSetLayout> layouts;

    for (const auto& descLayout : desc.descriptorSetLayouts) {
        if (descLayout != VK_NULL_HANDLE) {
            layouts.push_back(descLayout);
        }
    }

    if (!CreatePipelineLayout(layouts)) {
        return false;
    }

    std::vector<VkPipelineShaderStageCreateInfo> stageCreateInfos;
    for (const auto& stage : desc.shaderStages) {
        VkPipelineShaderStageCreateInfo stageInfo = {};
        stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stageInfo.stage = stage.stage;
        stageInfo.module = stage.module;
        stageInfo.pName = stage.entryPoint.c_str();
        stageCreateInfos.push_back(stageInfo);
    }

    VkPipelineVertexInputStateCreateInfo vertexInputInfo = {};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 0;
    vertexInputInfo.pVertexBindingDescriptions = nullptr;
    vertexInputInfo.vertexAttributeDescriptionCount = 0;
    vertexInputInfo.pVertexAttributeDescriptions = nullptr;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_FALSE;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendStateCreateInfo colorBlending = {};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = 1;

    VkPipelineColorBlendAttachmentState colorBlendAttachment = {};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | 
                                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_FALSE;
    colorBlending.pAttachments = &colorBlendAttachment;

    std::vector<VkDynamicState> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };

    VkPipelineDynamicStateCreateInfo dynamicState = {};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = static_cast<uint32_t>(stageCreateInfos.size());
    pipelineInfo.pStages = stageCreateInfos.data();
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = m_layout;
    pipelineInfo.renderPass = desc.renderPass;
    pipelineInfo.subpass = 0;

    VkResult result = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_pipeline);

    if (result != VK_SUCCESS) {
        LOG_ERROR("GraphicsPipeline", "Failed to create graphics pipeline: " + 
                 std::string(VkResultToString(result)));
        return false;
    }

    m_initialized = true;
    LOG_INFO("GraphicsPipeline", "Graphics pipeline created: " + m_name);

    return true;
}

void GraphicsPipeline::Begin(VkCommandBuffer commandBuffer) {
    if (!m_initialized || m_pipeline == VK_NULL_HANDLE) {
        LOG_ERROR("GraphicsPipeline", "Pipeline not initialized");
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
}

void GraphicsPipeline::End(VkCommandBuffer commandBuffer) {
}

void GraphicsPipeline::Bind(VkCommandBuffer commandBuffer) {
    Begin(commandBuffer);
}

void GraphicsPipeline::SetViewport(VkCommandBuffer commandBuffer, const VkViewport& viewport) {
    vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
}

void GraphicsPipeline::SetScissor(VkCommandBuffer commandBuffer, const VkRect2D& scissor) {
    vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
}

void GraphicsPipeline::BindVertexBuffers(VkCommandBuffer commandBuffer, const std::vector<VkBuffer>& buffers) {
    std::vector<VkDeviceSize> offsets(buffers.size(), 0);
    vkCmdBindVertexBuffers(commandBuffer, 0, static_cast<uint32_t>(buffers.size()), buffers.data(), offsets.data());
}

void GraphicsPipeline::BindIndexBuffer(VkCommandBuffer commandBuffer, VkBuffer buffer, VkIndexType indexType) {
    vkCmdBindIndexBuffer(commandBuffer, buffer, 0, indexType);
}

void GraphicsPipeline::Draw(VkCommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount) {
    vkCmdDraw(commandBuffer, vertexCount, instanceCount, 0, 0);
}

void GraphicsPipeline::DrawIndexed(VkCommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount) {
    vkCmdDrawIndexed(commandBuffer, indexCount, instanceCount, 0, 0, 0);
}

ComputePipeline::ComputePipeline(VkDevice device, const std::string& name)
    : RenderPipeline(device, name)
    , m_computeShader(VK_NULL_HANDLE) {
}

bool ComputePipeline::Initialize(const PipelineDescription& desc) {
    if (desc.type != PipelineType::Compute) {
        LOG_ERROR("ComputePipeline", "Invalid pipeline type");
        return false;
    }

    m_description = desc;

    if (desc.shaderStages.empty()) {
        LOG_ERROR("ComputePipeline", "No compute shader provided");
        return false;
    }

    m_computeShader = desc.shaderStages[0].module;

    std::vector<VkDescriptorSetLayout> layouts;

    for (const auto& descLayout : desc.descriptorSetLayouts) {
        if (descLayout != VK_NULL_HANDLE) {
            layouts.push_back(descLayout);
        }
    }

    if (!CreatePipelineLayout(layouts)) {
        return false;
    }

    VkPipelineShaderStageCreateInfo stageInfo = {};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = m_computeShader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = stageInfo;
    pipelineInfo.layout = m_layout;

    VkResult result = vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &m_pipeline);

    if (result != VK_SUCCESS) {
        LOG_ERROR("ComputePipeline", "Failed to create compute pipeline: " + 
                 std::string(VkResultToString(result)));
        return false;
    }

    m_initialized = true;
    LOG_INFO("ComputePipeline", "Compute pipeline created: " + m_name);

    return true;
}

void ComputePipeline::Begin(VkCommandBuffer commandBuffer) {
    if (!m_initialized || m_pipeline == VK_NULL_HANDLE) {
        LOG_ERROR("ComputePipeline", "Pipeline not initialized");
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
}

void ComputePipeline::End(VkCommandBuffer commandBuffer) {
}

void ComputePipeline::Bind(VkCommandBuffer commandBuffer) {
    Begin(commandBuffer);
}

void ComputePipeline::Dispatch(VkCommandBuffer commandBuffer, uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) {
    vkCmdDispatch(commandBuffer, groupCountX, groupCountY, groupCountZ);
}

void ComputePipeline::DispatchIndirect(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset) {
    vkCmdDispatchIndirect(commandBuffer, buffer, offset);
}

FSR3Pipeline::FSR3Pipeline(VkDevice device, VkPhysicalDevice physicalDevice,
                           VkCommandPool commandPool, VkQueue queue)
    : GraphicsPipeline(device, "FSR3Pipeline")
    , m_physicalDevice(physicalDevice)
    , m_commandPool(commandPool)
    , m_queue(queue)
    , m_frameInterpolationInitialized(false)
    , m_renderScale(1.0f)
    , m_sharpness(0.5f)
    , m_frameGenerationEnabled(true)
    , m_frameIndex(0) {
}

bool FSR3Pipeline::InitializeFSR3() {
    PipelineDescription desc;
    desc.type = PipelineType::Graphics;

    std::string shaderPath = "shaders/fsr3_upscale.comp.spv";

    std::vector<uint32_t> spirv = LoadSPIRVFile(shaderPath);

    if (spirv.empty()) {
        LOG_ERROR("FSR3Pipeline", "Failed to load FSR3 shader SPIR-V file: " + shaderPath);
        LOG_INFO("FSR3Pipeline", "Trying fallback path: fsr3_upscale.comp.spv");

        spirv = LoadSPIRVFile("fsr3_upscale.comp.spv");

        if (spirv.empty()) {
            LOG_ERROR("FSR3Pipeline", "Failed to load FSR3 shader from fallback path");
            LOG_INFO("FSR3Pipeline", "Please ensure SPIR-V shader files are compiled and placed in the shaders directory");
            LOG_INFO("FSR3Pipeline", "Compile using: glslangValidator -V --target-env vulkan1.2 -o fsr3_upscale.comp.spv fsr3_upscale.glsl");
            return false;
        }
    }

    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirv.size() * sizeof(uint32_t);
    createInfo.pCode = spirv.data();

    VkShaderModule shaderModule;
    VkResult result = vkCreateShaderModule(m_device, &createInfo, nullptr, &shaderModule);

    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR3Pipeline", "Failed to create FSR3 shader module: " + std::to_string(result));
        return false;
    }

    FSR3Vulkan::ShaderStageDescription shaderStage;
    shaderStage.module = shaderModule;
    shaderStage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    shaderStage.entryPoint = "main";
    desc.shaderStages.push_back(shaderStage);
    m_shaderModules.push_back(shaderModule);

    LOG_INFO("FSR3Pipeline", "FSR3 shader loaded successfully from SPIR-V");
    LOG_INFO("FSR3Pipeline", "SPIR-V size: " + std::to_string(spirv.size() * sizeof(uint32_t)) + " bytes");

    if (!GraphicsPipeline::Initialize(desc)) {
        LOG_ERROR("FSR3Pipeline", "Failed to initialize base pipeline");
        return false;
    }

    if (!CreateFSR3Context()) {
        LOG_ERROR("FSR3Pipeline", "Failed to create FSR3 context");
        return false;
    }

    if (!CreateFrameInterpolationContext()) {
        LOG_WARNING("FSR3Pipeline", "Frame interpolation context creation failed, frame generation will use fallback");
    }

    if (!CreateRenderTargets(1920, 1080)) {
        LOG_ERROR("FSR3Pipeline", "Failed to create render targets");
        return false;
    }

    if (!CreateDescriptorSets()) {
        LOG_ERROR("FSR3Pipeline", "Failed to create descriptor sets");
        return false;
    }

    m_initialized = true;
    LOG_INFO("FSR3Pipeline", "FSR3 pipeline initialized successfully");

    return true;
}

void FSR3Pipeline::Shutdown() {
    DestroyFrameInterpolationContext();

    if (m_descriptorSet != VK_NULL_HANDLE) {
        vkFreeDescriptorSets(m_device, m_descriptorPool, 1, &m_descriptorSet);
        m_descriptorSet = VK_NULL_HANDLE;
    }

    if (m_descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);
        m_descriptorPool = VK_NULL_HANDLE;
    }

    if (m_descriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(m_device, m_descriptorSetLayout, nullptr);
        m_descriptorSetLayout = VK_NULL_HANDLE;
    }

    if (m_uniformBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(m_device, m_uniformBuffer, nullptr);
        m_uniformBuffer = VK_NULL_HANDLE;
    }

    if (m_uniformMemory != VK_NULL_HANDLE) {
        vkFreeMemory(m_device, m_uniformMemory, nullptr);
        m_uniformMemory = VK_NULL_HANDLE;
    }

    if (m_linearSampler != VK_NULL_HANDLE) {
        vkDestroySampler(m_device, m_linearSampler, nullptr);
        m_linearSampler = VK_NULL_HANDLE;
    }

    if (m_nearestSampler != VK_NULL_HANDLE) {
        vkDestroySampler(m_device, m_nearestSampler, nullptr);
        m_nearestSampler = VK_NULL_HANDLE;
    }

    for (auto target : {m_inputTarget, m_outputTarget, m_motionVectorTarget, 
                         m_depthTarget, m_reactiveTarget, m_historyTarget, m_internalUpscaled}) {
        if (target.framebuffer != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(m_device, target.framebuffer, nullptr);
        }
        if (target.imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(m_device, target.imageView, nullptr);
        }
        if (target.image != VK_NULL_HANDLE) {
            vkDestroyImage(m_device, target.image, nullptr);
        }
        if (target.memory != VK_NULL_HANDLE) {
            vkFreeMemory(m_device, target.memory, nullptr);
        }
    }

    m_fsr3Context.reset();

    GraphicsPipeline::Shutdown();

    LOG_INFO("FSR3Pipeline", "FSR3 pipeline shutdown");
}

bool FSR3Pipeline::CreateFSR3Context() {
    m_fsr3Context = std::make_shared<fsr3::FSR3Context>();

    fsr3::ContextConfig config;
    config.sharpness = m_sharpness;
    config.enableFrameGeneration = m_frameGenerationEnabled;

    if (!m_fsr3Context->initialize(config, m_device, m_physicalDevice, m_queue)) {
        LOG_ERROR("FSR3Pipeline", "Failed to create FSR3 context");
        m_fsr3Context.reset();
        return false;
    }

    m_fsr3Context->setSharpness(m_sharpness);

    return true;
}

bool FSR3Pipeline::CreateRenderTargets(uint32_t width, uint32_t height) {
    m_inputTarget.width = width;
    m_inputTarget.height = height;
    m_inputTarget.format = VK_FORMAT_R16G16B16A16_SFLOAT;

    m_outputTarget.width = width;
    m_outputTarget.height = height;
    m_outputTarget.format = VK_FORMAT_R16G16B16A16_SFLOAT;

    m_motionVectorTarget.width = width;
    m_motionVectorTarget.height = height;
    m_motionVectorTarget.format = VK_FORMAT_R16G16_SFLOAT;

    m_depthTarget.width = width;
    m_depthTarget.height = height;
    m_depthTarget.format = VK_FORMAT_D32_SFLOAT;

    m_reactiveTarget.width = width;
    m_reactiveTarget.height = height;
    m_reactiveTarget.format = VK_FORMAT_R8_UNORM;

    m_historyTarget.width = width;
    m_historyTarget.height = height;
    m_historyTarget.format = VK_FORMAT_R16G16B16A16_SFLOAT;

    m_internalUpscaled.width = width;
    m_internalUpscaled.height = height;
    m_internalUpscaled.format = VK_FORMAT_R16G16B16A16_SFLOAT;

    if (m_linearSampler == VK_NULL_HANDLE) {
        VkSamplerCreateInfo samplerInfo = {};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
        VkResult result = vkCreateSampler(m_device, &samplerInfo, nullptr, &m_linearSampler);
        if (result != VK_SUCCESS) {
            LOG_ERROR("FSR3Pipeline", "Failed to create linear sampler");
            return false;
        }
    }

    if (m_nearestSampler == VK_NULL_HANDLE) {
        VkSamplerCreateInfo samplerInfo = {};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_NEAREST;
        samplerInfo.minFilter = VK_FILTER_NEAREST;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        VkResult result = vkCreateSampler(m_device, &samplerInfo, nullptr, &m_nearestSampler);
        if (result != VK_SUCCESS) {
            LOG_ERROR("FSR3Pipeline", "Failed to create nearest sampler");
            return false;
        }
    }

    LOG_INFO("FSR3Pipeline", "Render targets created: " + std::to_string(width) + "x" + std::to_string(height));

    return true;
}

bool FSR3Pipeline::CreateDescriptorSets() {
    VkDescriptorSetLayoutBinding bindings[] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {6, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {7, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}
    };

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 8;
    layoutInfo.pBindings = bindings;

    VkResult result = vkCreateDescriptorSetLayout(m_device, &layoutInfo, nullptr, &m_descriptorSetLayout);
    if (result != VK_SUCCESS) {
        LOG_ERROR("FSR3Pipeline", "Failed to create descriptor set layout: " + std::string(VkResultToString(result)));
        return false;
    }

    VkDescriptorPoolSize poolSizes[] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 100},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 100},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 100}
    };

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = 3;
    poolInfo.pPoolSizes = poolSizes;
    poolInfo.maxSets = 100;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;

    result = vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_descriptorPool);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(m_device, m_descriptorSetLayout, nullptr);
        LOG_ERROR("FSR3Pipeline", "Failed to create descriptor pool: " + std::string(VkResultToString(result)));
        return false;
    }

    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = m_descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &m_descriptorSetLayout;

    result = vkAllocateDescriptorSets(m_device, &allocInfo, &m_descriptorSet);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);
        vkDestroyDescriptorSetLayout(m_device, m_descriptorSetLayout, nullptr);
        LOG_ERROR("FSR3Pipeline", "Failed to allocate descriptor set: " + std::string(VkResultToString(result)));
        return false;
    }

    LOG_INFO("FSR3Pipeline", "Descriptor sets created successfully");

    return true;
}

void FSR3Pipeline::UpdateDescriptorSets() {
    if (m_descriptorSet == VK_NULL_HANDLE) {
        LOG_ERROR("FSR3Pipeline", "Descriptor set not allocated");
        return;
    }

    VkDescriptorImageInfo inputColorInfo = {};
    inputColorInfo.sampler = m_linearSampler;
    inputColorInfo.imageView = m_inputTarget.imageView;
    inputColorInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo depthInfo = {};
    depthInfo.sampler = m_nearestSampler;
    depthInfo.imageView = m_depthTarget.imageView;
    depthInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo motionVectorInfo = {};
    motionVectorInfo.sampler = m_nearestSampler;
    motionVectorInfo.imageView = m_motionVectorTarget.imageView;
    motionVectorInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo reactiveInfo = {};
    reactiveInfo.sampler = m_nearestSampler;
    reactiveInfo.imageView = m_reactiveTarget.imageView;
    reactiveInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo historyInfo = {};
    historyInfo.sampler = m_linearSampler;
    historyInfo.imageView = m_historyTarget.imageView;
    historyInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkDescriptorImageInfo outputColorInfo = {};
    outputColorInfo.imageView = m_outputTarget.imageView;
    outputColorInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorImageInfo internalUpscaledInfo = {};
    internalUpscaledInfo.imageView = m_internalUpscaled.imageView;
    internalUpscaledInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkDescriptorBufferInfo uniformBufferInfo = {};
    uniformBufferInfo.buffer = m_uniformBuffer;
    uniformBufferInfo.offset = 0;
    uniformBufferInfo.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet descriptorWrites[8];
    memset(descriptorWrites, 0, sizeof(descriptorWrites));

    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = m_descriptorSet;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[0].pImageInfo = &inputColorInfo;

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = m_descriptorSet;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[1].pImageInfo = &depthInfo;

    descriptorWrites[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[2].dstSet = m_descriptorSet;
    descriptorWrites[2].dstBinding = 2;
    descriptorWrites[2].descriptorCount = 1;
    descriptorWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[2].pImageInfo = &motionVectorInfo;

    descriptorWrites[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[3].dstSet = m_descriptorSet;
    descriptorWrites[3].dstBinding = 3;
    descriptorWrites[3].descriptorCount = 1;
    descriptorWrites[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[3].pImageInfo = &reactiveInfo;

    descriptorWrites[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[4].dstSet = m_descriptorSet;
    descriptorWrites[4].dstBinding = 4;
    descriptorWrites[4].descriptorCount = 1;
    descriptorWrites[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[4].pImageInfo = &historyInfo;

    descriptorWrites[5].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[5].dstSet = m_descriptorSet;
    descriptorWrites[5].dstBinding = 5;
    descriptorWrites[5].descriptorCount = 1;
    descriptorWrites[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[5].pImageInfo = &outputColorInfo;

    descriptorWrites[6].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[6].dstSet = m_descriptorSet;
    descriptorWrites[6].dstBinding = 6;
    descriptorWrites[6].descriptorCount = 1;
    descriptorWrites[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    descriptorWrites[6].pImageInfo = &internalUpscaledInfo;

    descriptorWrites[7].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[7].dstSet = m_descriptorSet;
    descriptorWrites[7].dstBinding = 7;
    descriptorWrites[7].descriptorCount = 1;
    descriptorWrites[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    descriptorWrites[7].pBufferInfo = &uniformBufferInfo;

    vkUpdateDescriptorSets(m_device, 8, descriptorWrites, 0, nullptr);

    LOG_DEBUG("FSR3Pipeline", "Descriptor sets updated");
}

bool FSR3Pipeline::Upscale(const RenderTarget& input, const RenderTarget& output,
                              const RenderTarget& motionVectors, const RenderTarget& depth,
                              float jitterX, float jitterY, float sharpness) {
    if (!m_initialized || !m_fsr3Context) {
        LOG_ERROR("FSR3Pipeline", "FSR3 pipeline not initialized");
        return false;
    }

    if (input.width == 0 || input.height == 0 || output.width == 0 || output.height == 0) {
        LOG_ERROR("FSR3Pipeline", "Invalid render target dimensions");
        return false;
    }

    // Allocate one-shot command buffer
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult allocResult = vkAllocateCommandBuffers(m_device, &allocInfo, &cmdBuffer);
    if (allocResult != VK_SUCCESS || cmdBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("FSR3Pipeline", "Failed to allocate command buffer");
        return false;
    }

    // Set sharpness on the context
    m_fsr3Context->setSharpness(sharpness);

    // Populate frame data
    fsr3::FrameData frameData{};
    frameData.colorImage = input.image;
    frameData.depthImage = depth.image;
    frameData.motionVectorImage = motionVectors.image;
    frameData.outputImage = output.image;
    frameData.depthFormat = depth.format;
    frameData.jitterX = jitterX;
    frameData.jitterY = jitterY;
    frameData.frameId = static_cast<int>(m_frameIndex++);
    frameData.resetHistory = false;

    // Begin command buffer
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkResult beginResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (beginResult != VK_SUCCESS) {
        LOG_ERROR("FSR3Pipeline", "Failed to begin command buffer: " + std::to_string(beginResult));
        vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);
        return false;
    }

    // Dispatch FSR3 upscaler
    bool dispatchOk = m_fsr3Context->dispatch(frameData, cmdBuffer);

    VkResult endResult = vkEndCommandBuffer(cmdBuffer);
    if (endResult != VK_SUCCESS) {
        LOG_ERROR("FSR3Pipeline", "Failed to end command buffer: " + std::to_string(endResult));
        vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);
        return false;
    }

    if (dispatchOk) {
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuffer;
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(m_device, &fenceInfo, nullptr, &fence);
        VkResult submitResult = vkQueueSubmit(m_queue, 1, &submitInfo, fence);
        if (submitResult == VK_SUCCESS) {
            vkWaitForFences(m_device, 1, &fence, VK_TRUE, UINT64_MAX);
            vkDestroyFence(m_device, fence, nullptr);
            LOG_DEBUG("FSR3Pipeline", "FSR3 upscale completed: " +
                     std::to_string(input.width) + "x" + std::to_string(input.height) + " -> " +
                     std::to_string(output.width) + "x" + std::to_string(output.height));
        } else {
            vkDestroyFence(m_device, fence, nullptr);
            LOG_ERROR("FSR3Pipeline", "Queue submit failed");
            dispatchOk = false;
        }
    }

    vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);
    return dispatchOk;
}

bool FSR3Pipeline::GenerateFrame(const RenderTarget& input, const RenderTarget& output,
                                const RenderTarget& motionVectors, const RenderTarget& depth,
                                float jitterX, float jitterY) {
    if (!m_initialized || !m_fsr3Context) {
        LOG_ERROR("FSR3Pipeline", "FSR3 pipeline not initialized");
        return false;
    }

    if (!m_frameGenerationEnabled) {
        LOG_WARNING("FSR3Pipeline", "Frame generation is disabled");
        return false;
    }

    if (input.width == 0 || input.height == 0 || output.width == 0 || output.height == 0) {
        LOG_ERROR("FSR3Pipeline", "Invalid render target dimensions for frame generation");
        return false;
    }

    if (input.image == VK_NULL_HANDLE || output.image == VK_NULL_HANDLE) {
        LOG_ERROR("FSR3Pipeline", "Invalid render target images for frame generation");
        return false;
    }

    if (motionVectors.image == VK_NULL_HANDLE) {
        LOG_ERROR("FSR3Pipeline", "Invalid motion vector image for frame generation");
        return false;
    }

    if (depth.image == VK_NULL_HANDLE) {
        LOG_ERROR("FSR3Pipeline", "Invalid depth image for frame generation");
        return false;
    }

    if (m_frameInterpolationInitialized) {
        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = m_commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
        VkResult allocResult = vkAllocateCommandBuffers(m_device, &allocInfo, &cmdBuffer);
        if (allocResult != VK_SUCCESS || cmdBuffer == VK_NULL_HANDLE) {
            LOG_ERROR("FSR3Pipeline", "Failed to allocate command buffer for frame generation");
            return DispatchFrameGenerationFallback(input, output, motionVectors, depth, jitterX, jitterY);
        }

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VkResult beginResult = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
        if (beginResult != VK_SUCCESS) {
            LOG_ERROR("FSR3Pipeline", "Failed to begin command buffer for frame generation");
            vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);
            return DispatchFrameGenerationFallback(input, output, motionVectors, depth, jitterX, jitterY);
        }

        FfxFrameInterpolationDispatchDescription dispatchDesc{};
        dispatchDesc.commandList = cmdBuffer;
        dispatchDesc.flags = 0;
        dispatchDesc.displaySize.width = output.width;
        dispatchDesc.displaySize.height = output.height;
        dispatchDesc.renderSize.width = input.width;
        dispatchDesc.renderSize.height = input.height;

        dispatchDesc.currentBackBuffer = CreateFfxResourceFromTarget(input, FFX_RESOURCE_STATE_COMPUTE_READ);
        dispatchDesc.currentBackBuffer_HUDLess = CreateFfxResourceFromTarget(input, FFX_RESOURCE_STATE_COMPUTE_READ);
        dispatchDesc.output = CreateFfxResourceFromTarget(output, FFX_RESOURCE_STATE_UNORDERED_ACCESS);

        dispatchDesc.dilatedDepth = CreateFfxResourceFromTarget(depth, FFX_RESOURCE_STATE_COMPUTE_READ);
        dispatchDesc.dilatedMotionVectors = CreateFfxResourceFromTarget(motionVectors, FFX_RESOURCE_STATE_COMPUTE_READ);
        dispatchDesc.reconstructedPrevDepth = CreateFfxResourceFromTarget(depth, FFX_RESOURCE_STATE_COMPUTE_READ);

        dispatchDesc.interpolationRect.left = 0;
        dispatchDesc.interpolationRect.top = 0;
        dispatchDesc.interpolationRect.width = static_cast<int32_t>(output.width);
        dispatchDesc.interpolationRect.height = static_cast<int32_t>(output.height);

        FfxResource nullResource{};
        dispatchDesc.opticalFlowVector = nullResource;
        dispatchDesc.opticalFlowSceneChangeDetection = nullResource;
        dispatchDesc.opticalFlowBufferSize.width = 0;
        dispatchDesc.opticalFlowBufferSize.height = 0;
        dispatchDesc.opticalFlowScale.x = 0.0f;
        dispatchDesc.opticalFlowScale.y = 0.0f;
        dispatchDesc.opticalFlowBlockSize = 0;

        dispatchDesc.cameraNear = 0.01f;
        dispatchDesc.cameraFar = 1000.0f;
        dispatchDesc.cameraFovAngleVertical = 1.0472f;
        dispatchDesc.viewSpaceToMetersFactor = 1.0f;

        float frameTimeDeltaMs = 16.67f;
        if (m_fsr3Context) {
            frameTimeDeltaMs = static_cast<float>(m_fsr3Context->getConfig().renderWidth) > 0
                ? 16.67f : 16.67f;
        }
        dispatchDesc.frameTimeDelta = frameTimeDeltaMs;
        dispatchDesc.reset = (m_frameIndex == 0);

        dispatchDesc.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
        dispatchDesc.minMaxLuminance[0] = 0.0f;
        dispatchDesc.minMaxLuminance[1] = 1.0f;

        FfxErrorCode fiResult = ffxFrameInterpolationDispatch(&m_frameInterpolationContext, &dispatchDesc);
        if (fiResult != FFX_OK) {
            LOG_ERROR("FSR3Pipeline", "ffxFrameInterpolationDispatch failed: %d", static_cast<int>(fiResult));
            vkEndCommandBuffer(cmdBuffer);
            vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);
            return DispatchFrameGenerationFallback(input, output, motionVectors, depth, jitterX, jitterY);
        }

        VkImageMemoryBarrier postBarrier = {};
        postBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        postBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        postBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
        postBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        postBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        postBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        postBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        postBarrier.image = output.image;
        postBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        postBarrier.subresourceRange.baseMipLevel = 0;
        postBarrier.subresourceRange.levelCount = 1;
        postBarrier.subresourceRange.baseArrayLayer = 0;
        postBarrier.subresourceRange.layerCount = 1;

        vkCmdPipelineBarrier(cmdBuffer,
                            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &postBarrier);

        VkResult endResult = vkEndCommandBuffer(cmdBuffer);
        if (endResult != VK_SUCCESS) {
            LOG_ERROR("FSR3Pipeline", "Failed to end command buffer for frame generation");
            vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);
            return false;
        }

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuffer;
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(m_device, &fenceInfo, nullptr, &fence);
        VkResult submitResult = vkQueueSubmit(m_queue, 1, &submitInfo, fence);
        if (submitResult != VK_SUCCESS) {
            LOG_ERROR("FSR3Pipeline", "Queue submit failed for frame generation");
            vkDestroyFence(m_device, fence, nullptr);
            vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);
            return false;
        }

        vkWaitForFences(m_device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(m_device, fence, nullptr);
        vkFreeCommandBuffers(m_device, m_commandPool, 1, &cmdBuffer);

        m_frameIndex++;
        LOG_DEBUG("FSR3Pipeline", "Frame interpolation completed: %ux%u -> %ux%u",
                 input.width, input.height, output.width, output.height);
        return true;
    }

    return DispatchFrameGenerationFallback(input, output, motionVectors, depth, jitterX, jitterY);
}

bool FSR3Pipeline::DispatchFrameGenerationFallback(const RenderTarget& input, const RenderTarget& output,
                                                    const RenderTarget& motionVectors, const RenderTarget& depth,
                                                    float jitterX, float jitterY) {
    LOG_WARNING("FSR3Pipeline", "Using temporal upscale fallback for frame generation");

    bool upscaleResult = Upscale(input, output, motionVectors, depth,
                                  jitterX, jitterY, m_sharpness);
    if (!upscaleResult) {
        LOG_ERROR("FSR3Pipeline", "Fallback upscale failed during frame generation");
        return false;
    }

    LOG_DEBUG("FSR3Pipeline", "Frame generation fallback (temporal upscale) completed");
    return true;
}

bool FSR3Pipeline::CreateFrameInterpolationContext() {
    if (m_frameInterpolationInitialized) {
        return true;
    }

    FfxFrameInterpolationContextDescription contextDesc{};
    contextDesc.flags = 0;

    if (m_fsr3Context) {
        const auto& config = m_fsr3Context->getConfig();
        if (config.enableDepthInverted) {
            contextDesc.flags |= FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INVERTED;
        }
        if (config.enableDepthInfinite) {
            contextDesc.flags |= FFX_FRAMEINTERPOLATION_ENABLE_DEPTH_INFINITE;
        }
        if (config.enableHDR) {
            contextDesc.flags |= FFX_FRAMEINTERPOLATION_ENABLE_HDR_COLOR_INPUT;
        }

        contextDesc.maxRenderSize.width = config.displayWidth;
        contextDesc.maxRenderSize.height = config.displayHeight;
        contextDesc.displaySize.width = config.displayWidth;
        contextDesc.displaySize.height = config.displayHeight;
    } else {
        contextDesc.maxRenderSize.width = 1920;
        contextDesc.maxRenderSize.height = 1080;
        contextDesc.displaySize.width = 1920;
        contextDesc.displaySize.height = 1080;
    }

    contextDesc.backBufferFormat = FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;

    FfxErrorCode createResult = ffxFrameInterpolationContextCreate(&m_frameInterpolationContext, &contextDesc);
    if (createResult != FFX_OK) {
        LOG_WARNING("FSR3Pipeline", "ffxFrameInterpolationContextCreate failed: %d", static_cast<int>(createResult));
        m_frameInterpolationInitialized = false;
        return false;
    }

    m_frameInterpolationInitialized = true;
    LOG_INFO("FSR3Pipeline", "Frame interpolation context created successfully");
    return true;
}

void FSR3Pipeline::DestroyFrameInterpolationContext() {
    if (!m_frameInterpolationInitialized) {
        return;
    }

    FfxErrorCode destroyResult = ffxFrameInterpolationContextDestroy(&m_frameInterpolationContext);
    if (destroyResult != FFX_OK) {
        LOG_ERROR("FSR3Pipeline", "ffxFrameInterpolationContextDestroy failed: %d", static_cast<int>(destroyResult));
    }

    m_frameInterpolationInitialized = false;
    LOG_INFO("FSR3Pipeline", "Frame interpolation context destroyed");
}

FfxSurfaceFormat FSR3Pipeline::VulkanFormatToFFXSurfaceFormat(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_UNORM:
            return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
        case VK_FORMAT_R8G8B8A8_SRGB:
        case VK_FORMAT_B8G8R8A8_SRGB:
            return FFX_SURFACE_FORMAT_R8G8B8A8_SRGB;
        case VK_FORMAT_R16G16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16_FLOAT;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
        case VK_FORMAT_R32G32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32_FLOAT;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT;
        case VK_FORMAT_D32_SFLOAT:
        case VK_FORMAT_R32_SFLOAT:
            return FFX_SURFACE_FORMAT_R32_FLOAT;
        case VK_FORMAT_D24_UNORM_S8_UINT:
        case VK_FORMAT_D16_UNORM:
        case VK_FORMAT_R16_UNORM:
            return FFX_SURFACE_FORMAT_R16_UNORM;
        case VK_FORMAT_R8_UNORM:
            return FFX_SURFACE_FORMAT_R8_UNORM;
        case VK_FORMAT_R16_SFLOAT:
            return FFX_SURFACE_FORMAT_R16_FLOAT;
        default:
            return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    }
}

FfxResource FSR3Pipeline::CreateFfxResourceFromTarget(const RenderTarget& target, FfxResourceStates state) {
    FfxResource resource{};
    resource.resource = reinterpret_cast<void*>(target.image);
    resource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    resource.description.format = VulkanFormatToFFXSurfaceFormat(target.format);
    resource.description.width = target.width;
    resource.description.height = target.height;
    resource.description.depth = 1;
    resource.description.mipCount = 1;
    resource.description.flags = FFX_RESOURCE_FLAGS_NONE;
    resource.description.usage = (state & FFX_RESOURCE_STATE_UNORDERED_ACCESS)
        ? FFX_RESOURCE_USAGE_UAV
        : FFX_RESOURCE_USAGE_READ_ONLY;
    resource.state = state;
    return resource;
}

void FSR3Pipeline::SetRenderScale(float scale) {
    m_renderScale = scale;
    if (m_fsr3Context) {
        m_fsr3Context->updateResolution(
            static_cast<uint32_t>(m_outputTarget.width * scale),
            static_cast<uint32_t>(m_outputTarget.height * scale),
            m_outputTarget.width, m_outputTarget.height);
    }
    LOG_INFO("FSR3Pipeline", "Render scale set to: " + std::to_string(scale));
}

void FSR3Pipeline::SetSharpness(float sharpness) {
    m_sharpness = sharpness;
    if (m_fsr3Context) {
        m_fsr3Context->setSharpness(sharpness);
    }
    LOG_INFO("FSR3Pipeline", "Sharpness set to: " + std::to_string(sharpness));
}

void FSR3Pipeline::SetFrameGenerationEnabled(bool enabled) {
    m_frameGenerationEnabled = enabled;
    if (enabled && m_initialized && !m_frameInterpolationInitialized) {
        if (!CreateFrameInterpolationContext()) {
            LOG_WARNING("FSR3Pipeline", "Failed to create frame interpolation context on enable");
        }
    }
    LOG_INFO("FSR3Pipeline", "Frame generation " + std::string(enabled ? "enabled" : "disabled"));
}

void FSR3Pipeline::Reset() {
    if (m_fsr3Context) {
        m_fsr3Context->resetHistory();
    }
    LOG_INFO("FSR3Pipeline", "FSR3 pipeline reset");
}

bool FSR3Pipeline::IsFrameGenerationSupported() const {
    return m_frameInterpolationInitialized || (m_fsr3Context && m_fsr3Context->isInitialized());
}

bool FSR3Pipeline::IsSuperResolutionSupported() const {
    return m_fsr3Context ? m_fsr3Context->isInitialized() : false;
}

FfxResource FSR3Pipeline::FfxResourceFromRenderTarget(const RenderTarget& target) {
    FfxResource resource = {};
    resource.resource = reinterpret_cast<void*>(target.image);
    return resource;
}

PipelineManager& PipelineManager::GetInstance() {
    static PipelineManager instance;
    return instance;
}

bool PipelineManager::Initialize(VkDevice device, VkPhysicalDevice physicalDevice,
                                 VkCommandPool commandPool, VkQueue queue) {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);

    m_device = device;
    m_physicalDevice = physicalDevice;
    m_commandPool = commandPool;
    m_queue = queue;

    LOG_INFO("PipelineManager", "Pipeline manager initialized");

    return true;
}

void PipelineManager::Shutdown() {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);

    ClearPipelines();

    m_device = VK_NULL_HANDLE;
    m_physicalDevice = VK_NULL_HANDLE;
    m_commandPool = VK_NULL_HANDLE;
    m_queue = VK_NULL_HANDLE;

    LOG_INFO("PipelineManager", "Pipeline manager shutdown");
}

std::shared_ptr<RenderPipeline> PipelineManager::GetPipeline(const std::string& name) {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);

    auto it = m_pipelines.find(name);
    if (it != m_pipelines.end()) {
        return it->second;
    }

    return nullptr;
}

void PipelineManager::RemovePipeline(const std::string& name) {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);

    m_pipelines.erase(name);
    LOG_INFO("PipelineManager", "Pipeline removed: " + name);
}

void PipelineManager::ClearPipelines() {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);

    m_pipelines.clear();
    m_fsr3Pipeline.reset();

    LOG_INFO("PipelineManager", "All pipelines cleared");
}

std::shared_ptr<FSR3Pipeline> PipelineManager::GetFSR3Pipeline() {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);
    return m_fsr3Pipeline;
}

void PipelineManager::RecreatePipelines() {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);

    LOG_INFO("PipelineManager", "Recreating pipelines...");

    for (auto& pair : m_pipelines) {
        if (pair.second) {
            pair.second->Recreate();
        }
    }

    LOG_INFO("PipelineManager", "Pipelines recreated");
}

void PipelineManager::LogPipelineStatus() const {
    std::lock_guard<std::mutex> lock(m_pipelinesMutex);

    LOG_INFO("PipelineManager", "Pipeline status:");
    for (const auto& pair : m_pipelines) {
        LOG_INFO("PipelineManager", "  - " + pair.first + ": " + 
                (pair.second->IsInitialized() ? "initialized" : "not initialized"));
    }
}

RenderCommandEncoder::RenderCommandEncoder(VkCommandBuffer commandBuffer, PipelineManager& pipelineManager)
    : m_commandBuffer(commandBuffer)
    , m_pipelineManager(pipelineManager) {
}

RenderCommandEncoder::~RenderCommandEncoder() {
}

void RenderCommandEncoder::BindPipeline(const std::string& pipelineName) {
    auto pipeline = m_pipelineManager.GetPipeline(pipelineName);
    if (pipeline) {
        m_currentPipeline = pipeline;
        pipeline->Bind(m_commandBuffer);
    } else {
        LOG_ERROR("RenderCommandEncoder", "Pipeline not found: " + pipelineName);
    }
}

void RenderCommandEncoder::BindGraphicsPipeline(const std::string& pipelineName) {
    auto pipeline = std::dynamic_pointer_cast<GraphicsPipeline>(m_pipelineManager.GetPipeline(pipelineName));
    if (pipeline) {
        m_currentPipeline = pipeline;
        pipeline->Bind(m_commandBuffer);
    } else {
        LOG_ERROR("RenderCommandEncoder", "Graphics pipeline not found: " + pipelineName);
    }
}

void RenderCommandEncoder::BindComputePipeline(const std::string& pipelineName) {
    auto pipeline = std::dynamic_pointer_cast<ComputePipeline>(m_pipelineManager.GetPipeline(pipelineName));
    if (pipeline) {
        m_currentPipeline = pipeline;
        pipeline->Bind(m_commandBuffer);
    } else {
        LOG_ERROR("RenderCommandEncoder", "Compute pipeline not found: " + pipelineName);
    }
}

void RenderCommandEncoder::BeginRenderPass(VkRenderPass renderPass, VkFramebuffer framebuffer,
                                          const VkRect2D& renderArea, const std::vector<VkClearValue>& clearValues) {
    VkRenderPassBeginInfo renderPassBegin = {};
    renderPassBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassBegin.renderPass = renderPass;
    renderPassBegin.framebuffer = framebuffer;
    renderPassBegin.renderArea = renderArea;
    renderPassBegin.clearValueCount = static_cast<uint32_t>(clearValues.size());
    renderPassBegin.pClearValues = clearValues.data();

    vkCmdBeginRenderPass(m_commandBuffer, &renderPassBegin, VK_SUBPASS_CONTENTS_INLINE);
}

void RenderCommandEncoder::EndRenderPass() {
    vkCmdEndRenderPass(m_commandBuffer);
}

void RenderCommandEncoder::BindVertexBuffers(const std::vector<VkBuffer>& buffers) {
    if (auto graphicsPipeline = std::dynamic_pointer_cast<GraphicsPipeline>(m_currentPipeline)) {
        graphicsPipeline->BindVertexBuffers(m_commandBuffer, buffers);
    }
}

void RenderCommandEncoder::BindIndexBuffer(VkBuffer buffer, VkIndexType indexType) {
    if (auto graphicsPipeline = std::dynamic_pointer_cast<GraphicsPipeline>(m_currentPipeline)) {
        graphicsPipeline->BindIndexBuffer(m_commandBuffer, buffer, indexType);
    }
}

void RenderCommandEncoder::BindDescriptorSets(VkPipelineLayout layout, const std::vector<VkDescriptorSet>& descriptorSets) {
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                           layout, 0, static_cast<uint32_t>(descriptorSets.size()),
                           descriptorSets.data(), 0, nullptr);
}

void RenderCommandEncoder::Draw(uint32_t vertexCount, uint32_t instanceCount) {
    if (auto graphicsPipeline = std::dynamic_pointer_cast<GraphicsPipeline>(m_currentPipeline)) {
        graphicsPipeline->Draw(m_commandBuffer, vertexCount, instanceCount);
    }
}

void RenderCommandEncoder::DrawIndexed(uint32_t indexCount, uint32_t instanceCount) {
    if (auto graphicsPipeline = std::dynamic_pointer_cast<GraphicsPipeline>(m_currentPipeline)) {
        graphicsPipeline->DrawIndexed(m_commandBuffer, indexCount, instanceCount);
    }
}

void RenderCommandEncoder::Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) {
    if (auto computePipeline = std::dynamic_pointer_cast<ComputePipeline>(m_currentPipeline)) {
        computePipeline->Dispatch(m_commandBuffer, groupCountX, groupCountY, groupCountZ);
    }
}

void RenderCommandEncoder::PipelineBarrier(VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                                          const std::vector<VkMemoryBarrier>& memoryBarriers,
                                          const std::vector<VkBufferMemoryBarrier>& bufferBarriers,
                                          const std::vector<VkImageMemoryBarrier>& imageBarriers) {
    vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0,
                        static_cast<uint32_t>(memoryBarriers.size()), memoryBarriers.data(),
                        static_cast<uint32_t>(bufferBarriers.size()), bufferBarriers.data(),
                        static_cast<uint32_t>(imageBarriers.size()), imageBarriers.data());
}

void RenderCommandEncoder::ImageMemoryBarrier(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                                             VkAccessFlags srcAccessMask, VkAccessFlags dstAccessMask,
                                             VkImageAspectFlags aspectMask) {
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = aspectMask;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = srcAccessMask;
    barrier.dstAccessMask = dstAccessMask;

    vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                        0, 0, nullptr, 0, nullptr, 1, &barrier);
}

}
