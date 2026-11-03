#include "fsr3_ui_separation.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <vector>
#include <array>

static const uint32_t COMPOSITE_VERTEX_SHADER_SPIRV[] = {
    0x07230203, 0x00010000, 0x00080001, 0x00000000, 0x00000011, 0x00000000,
    0x00020011, 0x00000001, 0x0006000b, 0x00000001, 0x4c534c47, 0x6474732e,
    0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f,
    0x00000004, 0x00000004, 0x6e69616d, 0x00000000, 0x00000009, 0x0000000b,
    0x00030010, 0x00000004, 0x00000007, 0x00030010, 0x00000005, 0x00000007,
    0x00070003, 0x00000002, 0x00000004, 0x00000000, 0x00000000, 0x00000000,
    0x00000004, 0x00040005, 0x00000004, 0x6e69616d, 0x00000000, 0x00040005,
    0x00000005, 0x74786574, 0x6f6f7274, 0x00050005, 0x00000009, 0x74786574,
    0x6f6f7274, 0x00000000, 0x00050005, 0x0000000b, 0x6f6c6f67, 0x6f6c6f63,
    0x00000000, 0x00040047, 0x00000009, 0x0000001e, 0x00000000, 0x00040047,
    0x0000000b, 0x0000001e, 0x00000000, 0x00040048, 0x00000005, 0x00000000,
    0x00000005, 0x00050048, 0x00000005, 0x00000000, 0x0000000b, 0x00000000,
    0x00050048, 0x00000005, 0x00000001, 0x0000000b, 0x00000001, 0x00030047,
    0x00000005, 0x00000002, 0x00020013, 0x00000002, 0x00030021, 0x00000003,
    0x00000002, 0x00030016, 0x00000006, 0x00000020, 0x00040017, 0x00000007,
    0x00000006, 0x00000002, 0x00040020, 0x00000008, 0x00000003, 0x00000007,
    0x00040020, 0x00000009, 0x00000009, 0x00000007, 0x00040017, 0x0000000a,
    0x00000006, 0x00000004, 0x00040020, 0x0000000b, 0x00000009, 0x0000000a,
    0x0004003b, 0x0000000b, 0x0000000c, 0x00000009, 0x00040015, 0x0000000d,
    0x00000020, 0x00000000, 0x0004002b, 0x0000000d, 0x0000000e, 0x00000001,
    0x00040020, 0x00000004, 0x00000003, 0x00000007, 0x00040020, 0x00000005,
    0x00000003, 0x00000007, 0x00050036, 0x00000002, 0x00000004, 0x00000000,
    0x00000003, 0x000200f8, 0x00000005, 0x00050041, 0x00000009, 0x0000000c,
    0x00000004, 0x0000000e, 0x0003003e, 0x00000009, 0x0000000c, 0x000100fd,
    0x00010038
};

static const uint32_t COMPOSITE_FRAGMENT_SHADER_SPIRV[] = {
    0x07230203, 0x00010000, 0x00080001, 0x00000000, 0x00000011, 0x00000000,
    0x00020011, 0x00000001, 0x0006000b, 0x00000001, 0x4c534c47, 0x6474732e,
    0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f,
    0x00000004, 0x00000004, 0x6e69616d, 0x00000000, 0x0000000c, 0x0000000e,
    0x00000010, 0x00000012, 0x00030010, 0x00000004, 0x00000007, 0x00030010,
    0x00000005, 0x00000007, 0x00070003, 0x00000002, 0x00000004, 0x00000000,
    0x00000000, 0x00000000, 0x00000004, 0x00040005, 0x00000004, 0x6e69616d,
    0x00000000, 0x00040005, 0x00000005, 0x74786574, 0x6f6f7274, 0x00050005,
    0x0000000c, 0x74786574, 0x6f6f7274, 0x00000000, 0x00050005, 0x0000000e,
    0x6f6c6f67, 0x6f6c6f63, 0x00000000, 0x00050005, 0x00000010, 0x656e6373,
    0x65646574, 0x00000000, 0x00050005, 0x00000012, 0x6f6c6f75, 0x746e7574,
    0x00000000, 0x00040047, 0x0000000c, 0x0000001e, 0x00000000, 0x00040047,
    0x0000000e, 0x0000001e, 0x00000000, 0x00040047, 0x00000010, 0x00000022,
    0x00000000, 0x00040047, 0x00000010, 0x00000021, 0x00000000, 0x00040047,
    0x00000012, 0x0000001e, 0x00000000, 0x00040047, 0x00000012, 0x00000022,
    0x00000001, 0x00040048, 0x00000005, 0x00000000, 0x00000005, 0x00050048,
    0x00000005, 0x00000000, 0x0000000b, 0x00000000, 0x00050048, 0x00000005,
    0x00000001, 0x0000000b, 0x00000001, 0x00030047, 0x00000005, 0x00000002,
    0x00020013, 0x00000002, 0x00030021, 0x00000003, 0x00000002, 0x00030016,
    0x00000006, 0x00000020, 0x00040017, 0x00000007, 0x00000006, 0x00000002,
    0x00040020, 0x00000008, 0x00000003, 0x00000007, 0x00040020, 0x00000009,
    0x00000007, 0x00000007, 0x00040017, 0x0000000a, 0x00000006, 0x00000004,
    0x00040020, 0x0000000b, 0x00000007, 0x0000000a, 0x0004003b, 0x0000000b,
    0x0000000c, 0x00000007, 0x00040015, 0x0000000d, 0x00000020, 0x00000000,
    0x0004002b, 0x0000000d, 0x0000000e, 0x00000001, 0x00040020, 0x00000004,
    0x00000003, 0x00000007, 0x00040020, 0x00000005, 0x00000003, 0x00000007,
    0x00040017, 0x0000000f, 0x00000006, 0x00000004, 0x00040020, 0x00000010,
    0x00000007, 0x0000000f, 0x0004003b, 0x00000010, 0x00000011, 0x00000007,
    0x00040020, 0x00000012, 0x00000007, 0x0000000f, 0x00040020, 0x00000013,
    0x00000009, 0x0000000f, 0x00090022, 0x00000014, 0x00000007, 0x00000011,
    0x00000000, 0x00000000, 0x00000000, 0x00000001, 0x00000001, 0x00030023,
    0x00000015, 0x00000014, 0x00090022, 0x00000016, 0x00000007, 0x00000011,
    0x00000000, 0x00000001, 0x00000000, 0x00000001, 0x00000001, 0x00030023,
    0x00000017, 0x00000016, 0x00020013, 0x00000018, 0x00030021, 0x00000019,
    0x00000018, 0x00030016, 0x0000001a, 0x00000020, 0x00040017, 0x0000001b,
    0x0000001a, 0x00000004, 0x00040020, 0x0000001c, 0x00000009, 0x0000001b,
    0x0004003b, 0x0000001c, 0x0000001d, 0x00000009, 0x00040015, 0x0000001e,
    0x00000020, 0x00000000, 0x0004002b, 0x0000001e, 0x0000001f, 0x00000000,
    0x0004002b, 0x0000001e, 0x00000020, 0x00000001, 0x0004002b, 0x0000001e,
    0x00000021, 0x00000002, 0x0004002b, 0x0000001e, 0x00000022, 0x00000003,
    0x0004002b, 0x0000001e, 0x00000023, 0x00000004, 0x00050036, 0x00000002,
    0x00000004, 0x00000000, 0x00000003, 0x000200f8, 0x00000005, 0x00050041,
    0x0000000c, 0x0000000c, 0x00000004, 0x0000000e, 0x0004003d, 0x0000000b,
    0x0000000d, 0x0000000c, 0x00050041, 0x00000010, 0x00000011, 0x00000004,
    0x0000000e, 0x0004003d, 0x00000010, 0x00000013, 0x00000011, 0x00050057,
    0x00000007, 0x00000014, 0x0000000d, 0x00000000, 0x00050041, 0x00000010,
    0x00000011, 0x00000004, 0x0000000e, 0x0004003d, 0x00000010, 0x00000015,
    0x00000011, 0x00050057, 0x00000007, 0x00000016, 0x00000015, 0x00000001,
    0x00050085, 0x00000007, 0x00000017, 0x00000014, 0x00000016, 0x00050041,
    0x0000001c, 0x0000001d, 0x00000004, 0x0000000e, 0x0004003d, 0x0000001c,
    0x0000001f, 0x0000001d, 0x00070058, 0x0000001b, 0x00000020, 0x00000017,
    0x0000001f, 0x00000020, 0x00000021, 0x0004003d, 0x00000010, 0x00000022,
    0x00000011, 0x00070058, 0x0000001b, 0x00000023, 0x00000017, 0x00000022,
    0x00000020, 0x00000021, 0x00050085, 0x0000001b, 0x00000024, 0x00000020,
    0x00000023, 0x00050081, 0x0000001b, 0x00000025, 0x00000024, 0x0000001f,
    0x00050041, 0x0000001c, 0x0000001d, 0x00000004, 0x0000000e, 0x0004003d,
    0x0000001c, 0x00000026, 0x0000001d, 0x00050088, 0x0000001b, 0x00000027,
    0x00000025, 0x00000026, 0x00050080, 0x0000001b, 0x00000028, 0x00000027,
    0x0000001f, 0x00050081, 0x0000001b, 0x00000029, 0x00000028, 0x0000001f,
    0x0003003e, 0x00000012, 0x00000029, 0x000100fd, 0x00010038
};

static const uint32_t UI_VERTEX_SHADER_SPIRV[] = {
    0x07230203, 0x00010000, 0x00080001, 0x00000000, 0x00000011, 0x00000000,
    0x00020011, 0x00000001, 0x0006000b, 0x00000001, 0x4c534c47, 0x6474732e,
    0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f,
    0x00000004, 0x00000004, 0x6e69616d, 0x00000000, 0x00000009, 0x0000000b,
    0x00030010, 0x00000004, 0x00000007, 0x00030010, 0x00000005, 0x00000007,
    0x00070003, 0x00000002, 0x00000004, 0x00000000, 0x00000000, 0x00000000,
    0x00000004, 0x00040005, 0x00000004, 0x6e69616d, 0x00000000, 0x00040005,
    0x00000005, 0x74786574, 0x6f6f7274, 0x00050005, 0x00000009, 0x74786574,
    0x6f6f7274, 0x00000000, 0x00050005, 0x0000000b, 0x6f6c6f67, 0x6f6c6f63,
    0x00000000, 0x00040047, 0x00000009, 0x0000001e, 0x00000000, 0x00040047,
    0x0000000b, 0x0000001e, 0x00000000, 0x00040048, 0x00000005, 0x00000000,
    0x00000005, 0x00050048, 0x00000005, 0x00000000, 0x0000000b, 0x00000000,
    0x00050048, 0x00000005, 0x00000001, 0x0000000b, 0x00000001, 0x00030047,
    0x00000005, 0x00000002, 0x00020013, 0x00000002, 0x00030021, 0x00000003,
    0x00000002, 0x00030016, 0x00000006, 0x00000020, 0x00040017, 0x00000007,
    0x00000006, 0x00000002, 0x00040020, 0x00000008, 0x00000003, 0x00000007,
    0x00040020, 0x00000009, 0x00000009, 0x00000007, 0x00040017, 0x0000000a,
    0x00000006, 0x00000004, 0x00040020, 0x0000000b, 0x00000009, 0x0000000a,
    0x0004003b, 0x0000000b, 0x0000000c, 0x00000009, 0x00040015, 0x0000000d,
    0x00000020, 0x00000000, 0x0004002b, 0x0000000d, 0x0000000e, 0x00000001,
    0x00040020, 0x00000004, 0x00000003, 0x00000007, 0x00040020, 0x00000005,
    0x00000003, 0x00000007, 0x00050036, 0x00000002, 0x00000004, 0x00000000,
    0x00000003, 0x000200f8, 0x00000005, 0x00050041, 0x00000009, 0x0000000c,
    0x00000004, 0x0000000e, 0x0003003e, 0x00000009, 0x0000000c, 0x000100fd,
    0x00010038
};

static const uint32_t UI_FRAGMENT_SHADER_SPIRV[] = {
    0x07230203, 0x00010000, 0x00080001, 0x00000000, 0x00000011, 0x00000000,
    0x00020011, 0x00000001, 0x0006000b, 0x00000001, 0x4c534c47, 0x6474732e,
    0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f,
    0x00000004, 0x00000004, 0x6e69616d, 0x00000000, 0x0000000c, 0x0000000e,
    0x00030010, 0x00000004, 0x00000007, 0x00030010, 0x00000005, 0x00000007,
    0x00070003, 0x00000002, 0x00000004, 0x00000000, 0x00000000, 0x00000000,
    0x00000004, 0x00040005, 0x00000004, 0x6e69616d, 0x00000000, 0x00040005,
    0x00000005, 0x74786574, 0x6f6f7274, 0x00050005, 0x0000000c, 0x74786574,
    0x6f6f7274, 0x00000000, 0x00050005, 0x0000000e, 0x6f6c6f67, 0x6f6c6f63,
    0x00000000, 0x00040047, 0x0000000c, 0x0000001e, 0x00000000, 0x00040047,
    0x0000000e, 0x0000001e, 0x00000000, 0x00040048, 0x00000005, 0x00000000,
    0x00000005, 0x00050048, 0x00000005, 0x00000000, 0x0000000b, 0x00000000,
    0x00050048, 0x00000005, 0x00000001, 0x0000000b, 0x00000001, 0x00030047,
    0x00000005, 0x00000002, 0x00020013, 0x00000002, 0x00030021, 0x00000003,
    0x00000002, 0x00030016, 0x00000006, 0x00000020, 0x00040017, 0x00000007,
    0x00000006, 0x00000002, 0x00040020, 0x00000008, 0x00000003, 0x00000007,
    0x00040020, 0x00000009, 0x00000007, 0x00000007, 0x00040017, 0x0000000a,
    0x00000006, 0x00000004, 0x00040020, 0x0000000b, 0x00000007, 0x0000000a,
    0x0004003b, 0x0000000b, 0x0000000c, 0x00000007, 0x00040015, 0x0000000d,
    0x00000020, 0x00000000, 0x0004002b, 0x0000000d, 0x0000000e, 0x00000001,
    0x00040020, 0x00000004, 0x00000003, 0x00000007, 0x00040020, 0x00000005,
    0x00000003, 0x00000007, 0x00040017, 0x0000000f, 0x00000006, 0x00000004,
    0x00040020, 0x00000010, 0x00000007, 0x0000000f, 0x0004003b, 0x00000010,
    0x00000011, 0x00000007, 0x00040020, 0x00000012, 0x00000007, 0x0000000f,
    0x00090022, 0x00000013, 0x00000007, 0x00000011, 0x00000000, 0x00000000,
    0x00000000, 0x00000001, 0x00000001, 0x00030023, 0x00000014, 0x00000013,
    0x00090022, 0x00000015, 0x00000007, 0x00000011, 0x00000000, 0x00000001,
    0x00000000, 0x00000001, 0x00000001, 0x00030023, 0x00000016, 0x00000015,
    0x00020013, 0x00000017, 0x00030021, 0x00000018, 0x00000017, 0x00030016,
    0x00000019, 0x00000020, 0x00040017, 0x0000001a, 0x00000019, 0x00000004,
    0x00040020, 0x0000001b, 0x00000009, 0x0000001a, 0x0004003b, 0x0000001b,
    0x0000001c, 0x00000009, 0x00040015, 0x0000001d, 0x00000020, 0x00000000,
    0x0004002b, 0x0000001d, 0x0000001e, 0x00000000, 0x0004002b, 0x0000001d,
    0x0000001f, 0x00000001, 0x0004002b, 0x0000001d, 0x00000020, 0x00000002,
    0x0004002b, 0x0000001d, 0x00000021, 0x00000003, 0x00050036, 0x00000002,
    0x00000004, 0x00000000, 0x00000003, 0x000200f8, 0x00000005, 0x00050041,
    0x0000000c, 0x0000000c, 0x00000004, 0x0000000e, 0x0004003d, 0x0000000b,
    0x0000000d, 0x0000000c, 0x00050057, 0x00000007, 0x00000013, 0x0000000d,
    0x00000000, 0x00050057, 0x00000007, 0x00000015, 0x00000013, 0x00000001,
    0x00050085, 0x00000007, 0x00000016, 0x00000013, 0x00000015, 0x00050041,
    0x0000001b, 0x0000001c, 0x00000004, 0x0000000e, 0x0004003d, 0x0000001b,
    0x0000001e, 0x0000001c, 0x00070058, 0x0000001a, 0x0000001f, 0x00000016,
    0x0000001e, 0x0000001e, 0x0000001f, 0x0004003d, 0x00000010, 0x00000020,
    0x00000011, 0x00070058, 0x0000001a, 0x00000021, 0x00000016, 0x00000020,
    0x0000001e, 0x0000001f, 0x00050085, 0x0000001a, 0x00000022, 0x0000001f,
    0x00000021, 0x0003003e, 0x00000012, 0x00000022, 0x000100fd, 0x00010038
};

uint32_t UISeparation::FindMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return UINT32_MAX;
}

VkShaderModule UISeparation::CreateShaderModule(VkDevice device, const uint32_t* code, size_t codeSize) {
    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = codeSize;
    createInfo.pCode = code;

    VkShaderModule shaderModule;
    VkResult result = vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return VK_NULL_HANDLE;
    }

    return shaderModule;
}

bool UISeparation::CreateRenderPass() {
    VkAttachmentDescription attachment = {};
    attachment.format = VK_FORMAT_R8G8B8A8_UNORM;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorRef = {};
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkRenderPassCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    createInfo.attachmentCount = 1;
    createInfo.pAttachments = &attachment;
    createInfo.subpassCount = 1;
    createInfo.pSubpasses = &subpass;

    VkResult result = vkCreateRenderPass(device_, &createInfo, nullptr, &uiRenderPass_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] :  UI , =%d\n", result);
        return false;
    }

    printf("[UISeparation] UI \n");
    return true;
}

bool UISeparation::CreateCompositeRenderPass() {
    VkAttachmentDescription attachment = {};
    attachment.format = VK_FORMAT_R8G8B8A8_UNORM;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorRef = {};
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkSubpassDependency dependency = {};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    createInfo.attachmentCount = 1;
    createInfo.pAttachments = &attachment;
    createInfo.subpassCount = 1;
    createInfo.pSubpasses = &subpass;
    createInfo.dependencyCount = 1;
    createInfo.pDependencies = &dependency;

    VkResult result = vkCreateRenderPass(device_, &createInfo, nullptr, &compositeRenderPass_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreateFramebuffer() {
    VkFramebufferCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    createInfo.renderPass = uiRenderPass_;
    createInfo.attachmentCount = 1;
    createInfo.pAttachments = &uiView_;
    createInfo.width = width_;
    createInfo.height = height_;
    createInfo.layers = 1;

    VkResult result = vkCreateFramebuffer(device_, &createInfo, nullptr, &uiFramebuffer_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] :  UI , =%d\n", result);
        return false;
    }

    printf("[UISeparation] UI : %ux%u\n", width_, height_);
    return true;
}

bool UISeparation::CreateOutputFramebuffer(VkImage outputImage) {
    if (outputView_) {
        vkDestroyImageView(device_, outputView_, nullptr);
        outputView_ = VK_NULL_HANDLE;
    }
    if (outputFramebuffer_) {
        vkDestroyFramebuffer(device_, outputFramebuffer_, nullptr);
        outputFramebuffer_ = VK_NULL_HANDLE;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = outputImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkResult result = vkCreateImageView(device_, &viewInfo, nullptr, &outputView_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    VkFramebufferCreateInfo fbInfo = {};
    fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbInfo.renderPass = compositeRenderPass_;
    fbInfo.attachmentCount = 1;
    fbInfo.pAttachments = &outputView_;
    fbInfo.width = width_;
    fbInfo.height = height_;
    fbInfo.layers = 1;

    result = vkCreateFramebuffer(device_, &fbInfo, nullptr, &outputFramebuffer_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    outputImage_ = outputImage;
    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreateDescriptorSetLayout() {
    std::array<VkDescriptorSetLayoutBinding, 2> bindings = {};

    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[0].pImmutableSamplers = nullptr;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].pImmutableSamplers = nullptr;

    VkDescriptorSetLayoutCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    createInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    createInfo.pBindings = bindings.data();

    VkResult result = vkCreateDescriptorSetLayout(device_, &createInfo, nullptr, &descriptorSetLayout_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreatePipelineLayout() {
    VkPipelineLayoutCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    createInfo.setLayoutCount = 1;
    createInfo.pSetLayouts = &descriptorSetLayout_;
    createInfo.pushConstantRangeCount = 0;
    createInfo.pPushConstantRanges = nullptr;

    VkResult result = vkCreatePipelineLayout(device_, &createInfo, nullptr, &pipelineLayout_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreateCompositePipeline() {
    vertexShader_ = CreateShaderModule(device_, COMPOSITE_VERTEX_SHADER_SPIRV, sizeof(COMPOSITE_VERTEX_SHADER_SPIRV));
    if (!vertexShader_) {
        printf("[UISeparation] : \n");
        return false;
    }

    fragmentShader_ = CreateShaderModule(device_, COMPOSITE_FRAGMENT_SHADER_SPIRV, sizeof(COMPOSITE_FRAGMENT_SHADER_SPIRV));
    if (!fragmentShader_) {
        printf("[UISeparation] : \n");
        return false;
    }

    std::array<VkPipelineShaderStageCreateInfo, 2> shaderStages = {};

    shaderStages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    shaderStages[0].module = vertexShader_;
    shaderStages[0].pName = "main";

    shaderStages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    shaderStages[1].module = fragmentShader_;
    shaderStages[1].pName = "main";

    VkVertexInputBindingDescription bindingDesc = {};
    bindingDesc.binding = 0;
    bindingDesc.stride = sizeof(CompositeVertex);
    bindingDesc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    std::array<VkVertexInputAttributeDescription, 2> attributeDescs = {};

    attributeDescs[0].binding = 0;
    attributeDescs[0].location = 0;
    attributeDescs[0].format = VK_FORMAT_R32G32_SFLOAT;
    attributeDescs[0].offset = offsetof(CompositeVertex, position);

    attributeDescs[1].binding = 0;
    attributeDescs[1].location = 1;
    attributeDescs[1].format = VK_FORMAT_R32G32_SFLOAT;
    attributeDescs[1].offset = offsetof(CompositeVertex, texCoord);

    VkPipelineVertexInputStateCreateInfo vertexInputInfo = {};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 1;
    vertexInputInfo.pVertexBindingDescriptions = &bindingDesc;
    vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescs.size());
    vertexInputInfo.pVertexAttributeDescriptions = attributeDescs.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkViewport viewport = {};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(width_);
    viewport.height = static_cast<float>(height_);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor = {};
    scissor.offset = {0, 0};
    scissor.extent = {width_, height_};

    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = &viewport;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_FALSE;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachment = {};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | 
                                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_TRUE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo colorBlending = {};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
    pipelineInfo.pStages = shaderStages.data();
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.layout = pipelineLayout_;
    pipelineInfo.renderPass = compositeRenderPass_;
    pipelineInfo.subpass = 0;

    VkResult result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &compositePipeline_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreateVertexBuffer() {
    CompositeVertex vertices[4] = {
        {{-1.0f, -1.0f}, {0.0f, 0.0f}},
        {{ 1.0f, -1.0f}, {1.0f, 0.0f}},
        {{-1.0f,  1.0f}, {0.0f, 1.0f}},
        {{ 1.0f,  1.0f}, {1.0f, 1.0f}}
    };

    VkDeviceSize bufferSize = sizeof(vertices);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = bufferSize;
    bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &vertexBuffer_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device_, vertexBuffer_, &memRequirements);

    uint32_t memoryTypeIndex = FindMemoryType(
        physicalDevice_,
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    if (memoryTypeIndex == UINT32_MAX) {
        printf("[UISeparation] : \n");
        vkDestroyBuffer(device_, vertexBuffer_, nullptr);
        vertexBuffer_ = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &vertexBufferMemory_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        vkDestroyBuffer(device_, vertexBuffer_, nullptr);
        vertexBuffer_ = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindBufferMemory(device_, vertexBuffer_, vertexBufferMemory_, 0);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        vkFreeMemory(device_, vertexBufferMemory_, nullptr);
        vkDestroyBuffer(device_, vertexBuffer_, nullptr);
        vertexBuffer_ = VK_NULL_HANDLE;
        vertexBufferMemory_ = VK_NULL_HANDLE;
        return false;
    }

    void* data;
    result = vkMapMemory(device_, vertexBufferMemory_, 0, bufferSize, 0, &data);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }
    memcpy(data, vertices, bufferSize);
    vkUnmapMemory(device_, vertexBufferMemory_);

    printf("[UISeparation] , =%llu\n", (unsigned long long)bufferSize);
    return true;
}

bool UISeparation::CreateSampler() {
    VkSamplerCreateInfo samplerInfo = {};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.mipLodBias = 0.0f;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;

    VkResult result = vkCreateSampler(device_, &samplerInfo, nullptr, &sampler_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreateDescriptorPool() {
    std::array<VkDescriptorPoolSize, 1> poolSizes = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[0].descriptorCount = 2;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    poolInfo.maxSets = 1;

    VkResult result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &descriptorPool_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreateDescriptorSet() {
    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool_;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &descriptorSetLayout_;

    VkResult result = vkAllocateDescriptorSets(device_, &allocInfo, &descriptorSet_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        return false;
    }

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::UpdateDescriptorSets(VkImageView sceneView, VkImageView uiView) {
    if (!descriptorSet_) {
        printf("[UISeparation] : \n");
        return false;
    }

    std::array<VkDescriptorImageInfo, 2> imageInfos = {};

    imageInfos[0].sampler = sampler_;
    imageInfos[0].imageView = sceneView;
    imageInfos[0].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    imageInfos[1].sampler = sampler_;
    imageInfos[1].imageView = uiView;
    imageInfos[1].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    std::array<VkWriteDescriptorSet, 2> descriptorWrites = {};

    descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[0].dstSet = descriptorSet_;
    descriptorWrites[0].dstBinding = 0;
    descriptorWrites[0].dstArrayElement = 0;
    descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[0].descriptorCount = 1;
    descriptorWrites[0].pImageInfo = &imageInfos[0];

    descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrites[1].dstSet = descriptorSet_;
    descriptorWrites[1].dstBinding = 1;
    descriptorWrites[1].dstArrayElement = 0;
    descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrites[1].descriptorCount = 1;
    descriptorWrites[1].pImageInfo = &imageInfos[1];

    vkUpdateDescriptorSets(device_, static_cast<uint32_t>(descriptorWrites.size()), descriptorWrites.data(), 0, nullptr);

    printf("[UISeparation] \n");
    return true;
}

bool UISeparation::CreateOutputResources(VkImage outputImage) {
    return CreateOutputFramebuffer(outputImage);
}

bool UISeparation::Initialize(
    uint32_t width,
    uint32_t height,
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkCommandPool commandPool,
    VkQueue graphicsQueue
) {
    if (!device || !physicalDevice) {
        printf("[UISeparation] : \n");
        return false;
    }

    device_ = device;
    physicalDevice_ = physicalDevice;
    commandPool_ = commandPool;
    graphicsQueue_ = graphicsQueue;
    width_ = width;
    height_ = height;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | 
                      VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &uiImage_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] :  UI , =%d\n", result);
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device_, uiImage_, &memRequirements);

    uint32_t memoryTypeIndex = FindMemoryType(
        physicalDevice,
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    if (memoryTypeIndex == UINT32_MAX) {
        printf("[UISeparation] : \n");
        vkDestroyImage(device_, uiImage_, nullptr);
        uiImage_ = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(device_, &allocInfo, nullptr, &uiMemory_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] :  UI , =%d\n", result);
        vkDestroyImage(device_, uiImage_, nullptr);
        uiImage_ = VK_NULL_HANDLE;
        return false;
    }

    result = vkBindImageMemory(device_, uiImage_, uiMemory_, 0);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] : , =%d\n", result);
        vkFreeMemory(device_, uiMemory_, nullptr);
        vkDestroyImage(device_, uiImage_, nullptr);
        uiImage_ = VK_NULL_HANDLE;
        uiMemory_ = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = uiImage_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(device_, &viewInfo, nullptr, &uiView_);
    if (result != VK_SUCCESS) {
        printf("[UISeparation] :  UI , =%d\n", result);
        vkDestroyImage(device_, uiImage_, nullptr);
        vkFreeMemory(device_, uiMemory_, nullptr);
        uiImage_ = VK_NULL_HANDLE;
        uiMemory_ = VK_NULL_HANDLE;
        return false;
    }

    if (!CreateRenderPass()) {
        Cleanup();
        return false;
    }

    if (!CreateCompositeRenderPass()) {
        Cleanup();
        return false;
    }

    if (!CreateFramebuffer()) {
        Cleanup();
        return false;
    }

    if (!CreateDescriptorSetLayout()) {
        Cleanup();
        return false;
    }

    if (!CreatePipelineLayout()) {
        Cleanup();
        return false;
    }

    if (!CreateSampler()) {
        Cleanup();
        return false;
    }

    if (!CreateDescriptorPool()) {
        Cleanup();
        return false;
    }

    if (!CreateDescriptorSet()) {
        Cleanup();
        return false;
    }

    if (!CreateVertexBuffer()) {
        Cleanup();
        return false;
    }

    if (!CreateCompositePipeline()) {
        Cleanup();
        return false;
    }

    ClearUIImage(VK_NULL_HANDLE);

    isInitialized_ = true;
    printf("[UISeparation] : %ux%u\n", width, height);
    return true;
}

void UISeparation::Cleanup() {
    if (vertexBuffer_) {
        vkDestroyBuffer(device_, vertexBuffer_, nullptr);
        vertexBuffer_ = VK_NULL_HANDLE;
    }

    if (vertexBufferMemory_) {
        vkFreeMemory(device_, vertexBufferMemory_, nullptr);
        vertexBufferMemory_ = VK_NULL_HANDLE;
    }

    if (compositePipeline_) {
        vkDestroyPipeline(device_, compositePipeline_, nullptr);
        compositePipeline_ = VK_NULL_HANDLE;
    }

    if (vertexShader_) {
        vkDestroyShaderModule(device_, vertexShader_, nullptr);
        vertexShader_ = VK_NULL_HANDLE;
    }

    if (fragmentShader_) {
        vkDestroyShaderModule(device_, fragmentShader_, nullptr);
        fragmentShader_ = VK_NULL_HANDLE;
    }

    if (pipelineLayout_) {
        vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
        pipelineLayout_ = VK_NULL_HANDLE;
    }

    if (descriptorSetLayout_) {
        vkDestroyDescriptorSetLayout(device_, descriptorSetLayout_, nullptr);
        descriptorSetLayout_ = VK_NULL_HANDLE;
    }

    if (descriptorPool_) {
        vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
        descriptorPool_ = VK_NULL_HANDLE;
    }

    if (sampler_) {
        vkDestroySampler(device_, sampler_, nullptr);
        sampler_ = VK_NULL_HANDLE;
    }

    if (uiFramebuffer_) {
        vkDestroyFramebuffer(device_, uiFramebuffer_, nullptr);
        uiFramebuffer_ = VK_NULL_HANDLE;
    }

    if (outputFramebuffer_) {
        vkDestroyFramebuffer(device_, outputFramebuffer_, nullptr);
        outputFramebuffer_ = VK_NULL_HANDLE;
    }

    if (outputView_) {
        vkDestroyImageView(device_, outputView_, nullptr);
        outputView_ = VK_NULL_HANDLE;
    }

    if (uiRenderPass_) {
        vkDestroyRenderPass(device_, uiRenderPass_, nullptr);
        uiRenderPass_ = VK_NULL_HANDLE;
    }

    if (compositeRenderPass_) {
        vkDestroyRenderPass(device_, compositeRenderPass_, nullptr);
        compositeRenderPass_ = VK_NULL_HANDLE;
    }

    if (uiView_) {
        vkDestroyImageView(device_, uiView_, nullptr);
        uiView_ = VK_NULL_HANDLE;
    }

    if (uiImage_) {
        vkDestroyImage(device_, uiImage_, nullptr);
        uiImage_ = VK_NULL_HANDLE;
    }

    if (uiMemory_) {
        vkFreeMemory(device_, uiMemory_, nullptr);
        uiMemory_ = VK_NULL_HANDLE;
    }

    imageLayoutCache_.clear();
    isInitialized_ = false;

    printf("[UISeparation] \n");
}

void UISeparation::BeginUICapture(VkCommandBuffer commandBuffer) {
    if (!commandBuffer || !isInitialized_) {
        printf("[UISeparation] : BeginUICapture \n");
        return;
    }

    ClearUIImage(commandBuffer);

    VkRenderPassBeginInfo renderPassInfo = {};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = uiRenderPass_;
    renderPassInfo.framebuffer = uiFramebuffer_;
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = {width_, height_};

    VkClearValue clearValue = {};
    clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    renderPassInfo.clearValueCount = 1;
    renderPassInfo.pClearValues = &clearValue;

    vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport = {};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(width_);
    viewport.height = static_cast<float>(height_);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

    VkRect2D scissor = {};
    scissor.offset = {0, 0};
    scissor.extent = {width_, height_};
    vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

    isUICapturing_ = true;
    printf("[UISeparation] UI \n");
}

void UISeparation::EndUICapture(VkCommandBuffer commandBuffer) {
    if (!commandBuffer || !isUICapturing_) {
        printf("[UISeparation] : EndUICapture \n");
        return;
    }

    vkCmdEndRenderPass(commandBuffer);

    TransitionUILayout(commandBuffer, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    isUICapturing_ = false;
    isUIReady_ = true;
    printf("[UISeparation] UI \n");
}

bool UISeparation::CompositeUI(
    VkCommandBuffer commandBuffer,
    VkImage sceneImage,
    VkImage outputImage
) {
    if (!commandBuffer || !sceneImage || !outputImage) {
        printf("[UISeparation] : CompositeUI \n");
        return false;
    }

    if (!isUIReady_) {
        CopyImage(commandBuffer, sceneImage, outputImage);
        return true;
    }

    if (!CreateOutputFramebuffer(outputImage)) {
        printf("[UISeparation] : \n");
        CopyImage(commandBuffer, sceneImage, outputImage);
        return true;
    }

    TransitionImageLayout(commandBuffer, sceneImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    TransitionUILayout(commandBuffer, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    TransitionImageLayout(commandBuffer, outputImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    VkImageView sceneView = VK_NULL_HANDLE;
    {
        VkImageViewCreateInfo viewInfo = {};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = sceneImage;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;

        VkResult result = vkCreateImageView(device_, &viewInfo, nullptr, &sceneView);
        if (result != VK_SUCCESS) {
            printf("[UISeparation] : , =%d\n", result);
            CopyImage(commandBuffer, sceneImage, outputImage);
            return true;
        }
    }

    UpdateDescriptorSets(sceneView, uiView_);

    VkRenderPassBeginInfo renderPassInfo = {};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = compositeRenderPass_;
    renderPassInfo.framebuffer = outputFramebuffer_;
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = {width_, height_};
    renderPassInfo.clearValueCount = 0;
    renderPassInfo.pClearValues = nullptr;

    vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport = {};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(width_);
    viewport.height = static_cast<float>(height_);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

    VkRect2D scissor = {};
    scissor.offset = {0, 0};
    scissor.extent = {width_, height_};
    vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipeline_);

    VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertexBuffer_, offsets);

    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &descriptorSet_, 0, nullptr);

    vkCmdDraw(commandBuffer, 4, 1, 0, 0);

    vkCmdEndRenderPass(commandBuffer);

    vkDestroyImageView(device_, sceneView, nullptr);

    TransitionImageLayout(commandBuffer, outputImage, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

    printf("[UISeparation] UI \n");
    return true;
}

void UISeparation::ClearUIImage(VkCommandBuffer commandBuffer) {
    if (!uiImage_) {
        return;
    }

    if (commandBuffer != VK_NULL_HANDLE) {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = uiImage_;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

        vkCmdPipelineBarrier(
            commandBuffer,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            0,
            0, nullptr,
            0, nullptr,
            1, &barrier
        );

        VkClearColorValue clearColor = {};
        clearColor.float32[0] = 0.0f;
        clearColor.float32[1] = 0.0f;
        clearColor.float32[2] = 0.0f;
        clearColor.float32[3] = 0.0f;

        VkImageSubresourceRange range = {};
        range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        range.baseMipLevel = 0;
        range.levelCount = 1;
        range.baseArrayLayer = 0;
        range.layerCount = 1;

        vkCmdClearColorImage(
            commandBuffer,
            uiImage_,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            &clearColor,
            1,
            &range
        );

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        vkCmdPipelineBarrier(
            commandBuffer,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            0,
            0, nullptr,
            0, nullptr,
            1, &barrier
        );
    }

    memset(&clearColor_, 0, sizeof(clearColor_));
}

void UISeparation::CompositeWithAlphaBlending(
    VkCommandBuffer commandBuffer,
    VkImage sceneImage,
    VkImage outputImage
) {
    if (!commandBuffer || !sceneImage || !outputImage || !uiImage_) {
        printf("[UISeparation] : \n");
        return;
    }

    TransitionImageLayout(commandBuffer, sceneImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    TransitionUILayout(commandBuffer, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    TransitionImageLayout(commandBuffer, outputImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    printf("[UISeparation] Alpha \n");
}

void UISeparation::CopyImage(
    VkCommandBuffer commandBuffer,
    VkImage srcImage,
    VkImage dstImage
) {
    if (!commandBuffer || !srcImage || !dstImage) {
        printf("[UISeparation] : \n");
        return;
    }

    VkImageMemoryBarrier srcBarrier = {};
    srcBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    srcBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    srcBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    srcBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    srcBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    srcBarrier.image = srcImage;
    srcBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    srcBarrier.subresourceRange.baseMipLevel = 0;
    srcBarrier.subresourceRange.levelCount = 1;
    srcBarrier.subresourceRange.baseArrayLayer = 0;
    srcBarrier.subresourceRange.layerCount = 1;
    srcBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    srcBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &srcBarrier
    );

    VkImageMemoryBarrier dstBarrier = {};
    dstBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    dstBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    dstBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    dstBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    dstBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    dstBarrier.image = dstImage;
    dstBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    dstBarrier.subresourceRange.baseMipLevel = 0;
    dstBarrier.subresourceRange.levelCount = 1;
    dstBarrier.subresourceRange.baseArrayLayer = 0;
    dstBarrier.subresourceRange.layerCount = 1;
    dstBarrier.srcAccessMask = 0;
    dstBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(
        commandBuffer,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &dstBarrier
    );

    VkImageCopy copyRegion = {};
    copyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.srcSubresource.mipLevel = 0;
    copyRegion.srcSubresource.baseArrayLayer = 0;
    copyRegion.srcSubresource.layerCount = 1;
    copyRegion.srcOffset = {0, 0, 0};
    copyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.dstSubresource.mipLevel = 0;
    copyRegion.dstSubresource.baseArrayLayer = 0;
    copyRegion.dstSubresource.layerCount = 1;
    copyRegion.dstOffset = {0, 0, 0};
    copyRegion.extent.width = width_;
    copyRegion.extent.height = height_;
    copyRegion.extent.depth = 1;

    vkCmdCopyImage(
        commandBuffer,
        srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        dstImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &copyRegion
    );

    imageLayoutCache_[srcImage] = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    imageLayoutCache_[dstImage] = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

    printf("[UISeparation] : %ux%u\n", width_, height_);
}

void UISeparation::TransitionImageLayout(
    VkCommandBuffer commandBuffer,
    VkImage image,
    VkImageLayout newLayout
) {
    if (!commandBuffer || !image) {
        printf("[UISeparation] : \n");
        return;
    }

    auto it = imageLayoutCache_.find(image);
    VkImageLayout oldLayout = (it != imageLayoutCache_.end()) ? it->second : VK_IMAGE_LAYOUT_UNDEFINED;

    if (oldLayout == newLayout) {
        return;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;

    VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;

    switch (newLayout) {
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            barrier.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
            dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            dstStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            break;
        case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
            barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            dstStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
            break;
        case VK_IMAGE_LAYOUT_GENERAL:
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            dstStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        default:
            printf("[UISeparation] :  %d\n", newLayout);
            break;
    }

    vkCmdPipelineBarrier(
        commandBuffer,
        srcStage,
        dstStage,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    imageLayoutCache_[image] = newLayout;

    printf("[UISeparation] : %d -> %d\n", oldLayout, newLayout);
}

void UISeparation::TransitionUILayout(
    VkCommandBuffer commandBuffer,
    VkImageLayout newLayout
) {
    TransitionImageLayout(commandBuffer, uiImage_, newLayout);
}

void UISeparation::SetUIRegion(float x, float y, float width, float height) {
    uiRegion_.x = x;
    uiRegion_.y = y;
    uiRegion_.width = width;
    uiRegion_.height = height;
    uiRegion_.enabled = true;
}

void UISeparation::DisableUIRegion() {
    uiRegion_.enabled = false;
}

VkImage UISeparation::GetUIImage() const {
    return uiImage_;
}

VkImageView UISeparation::GetUIView() const {
    return uiView_;
}

bool UISeparation::IsUIReady() const {
    return isUIReady_;
}

void UISeparation::Reset() {
    isUICapturing_ = false;
    isUIReady_ = false;
}

void UISeparation::AlphaBlendCPU(
    const float* sceneData,
    const float* uiData,
    float* outputData,
    uint32_t width,
    uint32_t height
) {
    if (!sceneData || !uiData || !outputData) {
        return;
    }

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            uint32_t index = y * width + x;

            float sr = sceneData[index * 4 + 0];
            float sg = sceneData[index * 4 + 1];
            float sb = sceneData[index * 4 + 2];
            float sa = sceneData[index * 4 + 3];

            float ur = uiData[index * 4 + 0];
            float ug = uiData[index * 4 + 1];
            float ub = uiData[index * 4 + 2];
            float ua = uiData[index * 4 + 3];

            float outR = sr * (1.0f - ua) + ur * ua;
            float outG = sg * (1.0f - ua) + ug * ua;
            float outB = sb * (1.0f - ua) + ub * ua;
            float outA = std::max(sa, ua);

            outputData[index * 4 + 0] = outR;
            outputData[index * 4 + 1] = outG;
            outputData[index * 4 + 2] = outB;
            outputData[index * 4 + 3] = outA;
        }
    }
}
