#include "fsr2_vulkan.h"
#include "fsr3_constants.h"
#include "fsr3_shader_compiler.h"
#include <cstring>
#include <cmath>
#include <algorithm>
#include <chrono>
#include <fstream>

#ifdef NDEBUG
    #define FSR2_VK_LOG_INFO(fmt, ...)
    #define FSR2_VK_LOG_ERROR(fmt, ...) printf("[FSR2-VK ERROR] " fmt "\n", ##__VA_ARGS__)
    #define FSR2_VK_LOG_WARN(fmt, ...) printf("[FSR2-VK WARN] " fmt "\n", ##__VA_ARGS__)
    #define FSR2_VK_LOG_DEBUG(fmt, ...)
#else
    #define FSR2_VK_LOG_INFO(fmt, ...)  printf("[FSR2-VK] " fmt "\n", ##__VA_ARGS__)
    #define FSR2_VK_LOG_ERROR(fmt, ...) printf("[FSR2-VK ERROR] " fmt "\n", ##__VA_ARGS__)
    #define FSR2_VK_LOG_WARN(fmt, ...) printf("[FSR2-VK WARN] " fmt "\n", ##__VA_ARGS__)
    #define FSR2_VK_LOG_DEBUG(fmt, ...) printf("[FSR2-VK DEBUG] " fmt "\n", ##__VA_ARGS__)
#endif

static constexpr float FSR2_SCALE_NATIVE = 1.0f;
static constexpr float FSR2_SCALE_QUALITY = 0.66666667f;
static constexpr float FSR2_SCALE_BALANCED = 0.58823529f;
static constexpr float FSR2_SCALE_PERFORMANCE = 0.5f;
static constexpr float FSR2_SCALE_ULTRA_PERFORMANCE = 0.33333333f;

static constexpr uint32_t FSR2_VK_MAX_DESCRIPTOR_SETS = 16;
static constexpr uint32_t FSR2_VK_PUSH_CONSTANT_SIZE = 128;

static float HaltonSequence(int index, int base) {
    float result = 0.0f;
    float f = 1.0f / base;
    int i = index;

    while (i > 0) {
        result += f * (i % base);
        i /= base;
        f /= base;
    }

    return result;
}

static float GetRenderScale(FSR3QualityMode mode) {
    switch (mode) {
        case FSR3_QUALITY_NATIVE: return FSR2_SCALE_NATIVE;
        case FSR3_QUALITY_QUALITY: return FSR2_SCALE_QUALITY;
        case FSR3_QUALITY_BALANCED: return FSR2_SCALE_BALANCED;
        case FSR3_QUALITY_PERFORMANCE: return FSR2_SCALE_PERFORMANCE;
        case FSR3_QUALITY_ULTRA_PERFORMANCE: return FSR2_SCALE_ULTRA_PERFORMANCE;
        default: return FSR2_SCALE_QUALITY;
    }
}

static const char* FSR2_VK_RECONSTRUCT_DEPTH_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable
#extension GL_EXT_shader_16bit_storage : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D depthTexture;
layout(binding = 1, r32) uniform writeonly uimage2D outputDepth;

layout(push_constant) uniform ReconstructParams {
    vec2 renderSize;
    vec2 depthSize;
    vec2 motionSize;
    vec2 jitter;
    float nearPlane;
    float farPlane;
    int depthInverted;
    int depthInfinite;
} params;

float GetViewSpaceDepth(float deviceDepth) {
    float nearPlane = params.nearPlane;
    float farPlane = params.farPlane;
    bool inverted = params.depthInverted != 0;
    bool infinite = params.depthInfinite != 0;
    
    if (inverted) {
        if (infinite) {
            return nearPlane / deviceDepth;
        } else {
            float fDeviceToViewDepth0 = nearPlane * farPlane / (farPlane - nearPlane);
            float fDeviceToViewDepth1 = nearPlane * farPlane / (nearPlane - farPlane);
            return fDeviceToViewDepth1 / (deviceDepth - fDeviceToViewDepth0);
        }
    } else {
        if (infinite) {
            return nearPlane / deviceDepth;
        } else {
            float fDeviceToViewDepth0 = nearPlane / (nearPlane - farPlane);
            float fDeviceToViewDepth1 = nearPlane * farPlane / (nearPlane - farPlane);
            return fDeviceToViewDepth1 / (deviceDepth - fDeviceToViewDepth0);
        }
    }
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy) * 2;
    
    if (coord.x >= int(params.depthSize.x) || coord.y >= int(params.depthSize.y)) {
        return;
    }
    
    float depth = texelFetch(depthTexture, coord, 0).r;
    float viewDepth = GetViewSpaceDepth(depth);
    
    ivec2 outputCoord = coord;
    imageStore(outputDepth, outputCoord, vec4(viewDepth, 0.0, 0.0, 1.0));
}
)";

static const char* FSR2_VK_DILATE_DEPTH_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D depthTexture;
layout(binding = 1, r32) uniform writeonly uimage2D dilatedDepth;

layout(push_constant) uniform DilateParams {
    vec2 renderSize;
    vec2 dilatedSize;
} params;

void main() {
    ivec2 dilatedCoord = ivec2(gl_GlobalInvocationID.xy);
    
    if (dilatedCoord.x >= int(params.dilatedSize.x) || dilatedCoord.y >= int(params.dilatedSize.y)) {
        return;
    }
    
    vec2 renderCoord = vec2(dilatedCoord) * (params.renderSize / params.dilatedSize);
    ivec2 baseCoord = ivec2(floor(renderCoord));
    
    float depth00 = texelFetch(depthTexture, baseCoord + ivec2(0, 0), 0).r;
    float depth10 = texelFetch(depthTexture, baseCoord + ivec2(1, 0), 0).r;
    float depth01 = texelFetch(depthTexture, baseCoord + ivec2(0, 1), 0).r;
    float depth11 = texelFetch(depthTexture, baseCoord + ivec2(1, 1), 0).r;
    
    vec2 frac = fract(renderCoord);
    float top = mix(depth00, depth10, frac.x);
    float bottom = mix(depth01, depth11, frac.x);
    float depth = mix(top, bottom, frac.y);
    
    imageStore(dilatedDepth, dilatedCoord, vec4(depth, 0.0, 0.0, 1.0));
}
)";

static const char* FSR2_VK_DILATE_MOTION_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D motionTexture;
layout(binding = 1, r32) uniform writeonly uimage2D dilatedMotion;

layout(push_constant) uniform DilateMotionParams {
    vec2 renderSize;
    vec2 dilatedSize;
} params;

void main() {
    ivec2 dilatedCoord = ivec2(gl_GlobalInvocationID.xy);
    
    if (dilatedCoord.x >= int(params.dilatedSize.x) || dilatedCoord.y >= int(params.dilatedSize.y)) {
        return;
    }
    
    vec2 renderCoord = vec2(dilatedCoord) * (params.renderSize / params.dilatedSize);
    ivec2 baseCoord = ivec2(floor(renderCoord));
    
    vec2 motion00 = texelFetch(motionTexture, baseCoord + ivec2(0, 0), 0).rg;
    vec2 motion10 = texelFetch(motionTexture, baseCoord + ivec2(1, 0), 0).rg;
    vec2 motion01 = texelFetch(motionTexture, baseCoord + ivec2(0, 1), 0).rg;
    vec2 motion11 = texelFetch(motionTexture, baseCoord + ivec2(1, 1), 0).rg;
    
    vec2 frac = fract(renderCoord);
    vec2 top = mix(motion00, motion10, frac.x);
    vec2 bottom = mix(motion01, motion11, frac.x);
    vec2 motion = mix(top, bottom, frac.y);
    
    imageStore(dilatedMotion, dilatedCoord, vec4(motion, 0.0, 1.0));
}
)";

static const char* FSR2_VK_DEPTH_CLIP_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D currentDepth;
layout(binding = 1) uniform sampler2D previousDepth;
layout(binding = 2) uniform sampler2D motionTexture;
layout(binding = 3, r32) uniform writeonly uimage2D depthClipOutput;

layout(push_constant) uniform DepthClipParams {
    vec2 renderSize;
    float nearPlane;
    float farPlane;
    int depthInverted;
    int depthInfinite;
} params;

float GetViewSpaceDepth(float deviceDepth) {
    float nearPlane = params.nearPlane;
    float farPlane = params.farPlane;
    bool inverted = params.depthInverted != 0;
    bool infinite = params.depthInfinite != 0;
    
    if (inverted) {
        if (infinite) {
            return nearPlane / deviceDepth;
        } else {
            float fDeviceToViewDepth0 = nearPlane * farPlane / (farPlane - nearPlane);
            float fDeviceToViewDepth1 = nearPlane * farPlane / (nearPlane - farPlane);
            return fDeviceToViewDepth1 / (deviceDepth - fDeviceToViewDepth0);
        }
    } else {
        if (infinite) {
            return nearPlane / deviceDepth;
        } else {
            float fDeviceToViewDepth0 = nearPlane / (nearPlane - farPlane);
            float fDeviceToViewDepth1 = nearPlane * farPlane / (nearPlane - farPlane);
            return fDeviceToViewDepth1 / (deviceDepth - fDeviceToViewDepth0);
        }
    }
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(params.renderSize.x) || coord.y >= int(params.renderSize.y)) {
        return;
    }
    
    float currentD = texelFetch(currentDepth, coord, 0).r;
    float previousD = texelFetch(previousDepth, coord, 0).r;
    vec2 motion = texelFetch(motionTexture, coord, 0).rg;
    
    float currentViewDepth = GetViewSpaceDepth(currentD);
    float previousViewDepth = GetViewSpaceDepth(previousD);
    
    float depthDiff = currentViewDepth - previousViewDepth;
    
    float clipFactor = 1.0;
    if (depthDiff > 0.0) {
        float halfViewportWidth = sqrt(params.renderSize.x * params.renderSize.x + params.renderSize.y * params.renderSize.y);
        float depthThreshold = max(currentViewDepth, previousViewDepth);
        
        const float KSEP = 1.37e-05;
        float requiredDepthSeparation = KSEP * halfViewportWidth * depthThreshold;
        
        const float REFERENCE_DIAGONAL = 1920.0;
        float resolutionFactor = min(1.0, halfViewportWidth / REFERENCE_DIAGONAL);
        float power = 1.0 + 2.0 * resolutionFactor;
        
        float depthClip = pow(min(1.0, requiredDepthSeparation / depthDiff), power);
        clipFactor = min(1.0, 1.0 - depthClip);
    }
    
    imageStore(depthClipOutput, coord, vec4(clipFactor, 0.0, 0.0, 1.0));
}
)";

static const char* FSR2_VK_LOCK_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D currentColor;
layout(binding = 1, r32) uniform writeonly uimage2D lockStatus;
layout(binding = 2, r32) uniform writeonly uimage2D lockInput;

layout(binding = 3, r32) uniform writeonly uimage2D farTexture;

layout(push_constant) uniform LockParams {
    vec2 renderSize;
    vec2 jitter;
    float deltaTime;
    int frameIndex;
} params;

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(params.renderSize.x) || coord.y >= int(params.renderSize.y)) {
        return;
    }
    
    vec4 current = texelFetch(currentColor, coord, 0);
    
    float luminance = dot(current.rgb, vec3(0.2126, 0.7152, 0.0722));
    
    float lockThreshold = 0.9;
    float lockStrength = 1.0;
    
    float lockStatus = (luminance > lockThreshold) ? lockStrength : 0.0;
    
    imageStore(lockStatus, coord, vec4(lockStatus, 0.0, 0.0, 1.0));
    imageStore(lockInput, coord, current);
    
    if (luminance > lockThreshold) {
        imageStore(farTexture, coord, vec4(1.0, 0.0, 0.0, 1.0));
    } else {
        imageStore(farTexture, coord, vec4(0.0, 0.0, 0.0, 1.0));
    }
}
)";

static const char* FSR2_VK_ACCUMULATE_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable
#extension GL_KHR_shader_subgroup_basic : enable
#extension GL_KHR_shader_subgroup_ballot : enable
#extension GL_KHR_shader_subgroup_arithmetic : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D currentColor;
layout(binding = 1) uniform sampler2D historyColor;
layout(binding = 2) uniform sampler2D motionTexture;
layout(binding = 3) uniform sampler2D depthClip;
layout(binding = 4) uniform sampler2D reactiveMask;
layout(binding = 5, r32) uniform writeonly uimage2D accumulatedOutput;

layout(push_constant) uniform AccumulateParams {
    vec2 renderSize;
    vec2 outputSize;
    vec2 jitter;
    vec2 motionScale;
    float deltaTime;
    float nearPlane;
    float farPlane;
    int frameIndex;
    int resetHistory;
} params;

vec3 RGBToYCoCg(vec3 rgb) {
    float Y = dot(rgb, vec3(0.25, 0.5, 0.25));
    float Co = rgb.r - rgb.b;
    float Cg = -rgb.r + 2.0 * rgb.g - rgb.b;
    return vec3(Y, Co, Cg);
}

vec3 YCoCgToRGB(vec3 ycocg) {
    float R = ycocg.x + ycocg.y - ycocg.z;
    float G = ycocg.x + ycocg.z;
    float B = ycocg.x - ycocg.y - ycocg.z;
    return vec3(R, G, B);
}

vec3 ClipAABB(vec3 history, vec3 currentMin, vec3 currentMax) {
    return clamp(history, currentMin, currentMax);
}

void main() {
    ivec2 outputCoord = ivec2(gl_GlobalInvocationID.xy);
    
    if (outputCoord.x >= int(params.outputSize.x) || outputCoord.y >= int(params.outputSize.y)) {
        return;
    }
    
    vec2 renderCoord = vec2(outputCoord) * (params.renderSize / params.outputSize);
    
    vec4 current = texelFetch(currentColor, ivec2(renderCoord), 0);
    vec3 currentYCoCg = RGBToYCoCg(current.rgb);
    
    if (params.resetHistory != 0) {
        imageStore(accumulatedOutput, outputCoord, current);
        return;
    }
    
    vec2 motion = texelFetch(motionTexture, ivec2(renderCoord), 0).rg * params.motionScale;
    vec2 historyCoord = renderCoord - motion * (params.outputSize / params.renderSize);
    
    float depthClipFactor = texelFetch(depthClip, ivec2(renderCoord), 0).r;
    
    vec4 history = vec4(0.0);
    bool validHistory = false;
    
    if (historyCoord.x >= 0.0 && historyCoord.x < params.renderSize.x &&
        historyCoord.y >= 0.0 && historyCoord.y < params.renderSize.y && depthClipFactor > 0.1) {
        history = texture(historyColor, historyCoord / params.renderSize);
        validHistory = true;
    }
    
    vec3 historyYCoCg = validHistory ? RGBToYCoCg(history.rgb) : currentYCoCg;
    
    vec3 aabbMin = min(currentYCoCg, historyYCoCg);
    vec3 aabbMax = max(currentYCoCg, historyYCoCg);
    
    vec3 boxCenter = (aabbMin + aabbMax) * 0.5;
    vec3 boxVec = (aabbMax - aabbMin) * 0.5;
    
    float motionLength = length(motion);
    float velocityFactor = min(1.0, motionLength / 20.0);
    float scaleFactor = 1.0 / (params.renderSize.x / params.outputSize.x);
    float boxScale = max(velocityFactor, pow(scaleFactor, 3.0));
    boxScale = mix(scaleFactor * 20.0, 1.0, boxScale);
    
    vec3 scaledBoxVec = boxVec * boxScale;
    vec3 clippedMin = max(aabbMin, boxCenter - scaledBoxVec);
    vec3 clippedMax = min(aabbMax, boxCenter + scaledBoxVec);
    
    bool needsRectification = any(lessThan(historyYCoCg, clippedMin) || greaterThan(historyYCoCg, clippedMax));
    
    vec3 rectifiedHistory = needsRectification ? clamp(historyYCoCg, clippedMin, clippedMax) : historyYCoCg;
    
    float accumulationFactor = validHistory ? (1.0 - velocityFactor * 0.9) : 0.0;
    accumulationFactor = clamp(accumulationFactor, 0.1, 0.9);
    
    vec3 resultYCoCg = mix(rectifiedHistory, currentYCoCg, accumulationFactor);
    vec3 resultRGB = YCoCgToRGB(resultYCoCg);
    
    imageStore(accumulatedOutput, outputCoord, vec4(resultRGB, current.a));
}
)";

static const char* FSR2_VK_UPSAMPLE_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0) uniform sampler2D accumulatedTexture;
layout(binding = 1, r32) uniform writeonly uimage2D upsampledOutput;

layout(push_constant) uniform UpsampleParams {
    vec2 renderSize;
    vec2 outputSize;
    vec2 jitter;
    float sharpness;
} params;

float Lanczos2Approx(float x) {
    float absX = abs(x);
    if (absX < 1e-6) return 1.0;
    if (absX >= 2.0) return 0.0;
    
    const float PI = 3.14159265359;
    return (sin(PI * x) / (PI * x)) * (sin(0.5 * PI * x) / (0.5 * PI * x));
}

void main() {
    ivec2 outputCoord = ivec2(gl_GlobalInvocationID.xy);
    
    if (outputCoord.x >= int(params.outputSize.x) || outputCoord.y >= int(params.outputSize.y)) {
        return;
    }
    
    vec2 renderCoord = (vec2(outputCoord) + 0.5) * (params.renderSize / params.outputSize) - params.jitter * params.renderSize - 0.5;
    
    ivec2 baseCoord = ivec2(floor(renderCoord));
    vec2 frac = fract(renderCoord);
    
    vec4 color = vec4(0.0);
    float weightSum = 0.0;
    
    vec3 aabbMin = vec3(1e10);
    vec3 aabbMax = vec3(-1e10);
    
    for (int y = -1; y <= 2; y++) {
        for (int x = -1; x <= 2; x++) {
            ivec2 sampleCoord = baseCoord + ivec2(x, y);
            sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(params.renderSize) - 1);
            
            vec4 sample = texelFetch(accumulatedTexture, sampleCoord, 0);
            
            float weightX = Lanczos2Approx(float(x) - frac.x);
            float weightY = Lanczos2Approx(float(y) - frac.y);
            float weight = weightX * weightY;
            
            color += sample * weight;
            weightSum += weight;
            
            aabbMin = min(aabbMin, sample.rgb);
            aabbMax = max(aabbMax, sample.rgb);
        }
    }
    
    if (weightSum > 1e-6) {
        color /= weightSum;
        color.rgb = clamp(color.rgb, aabbMin, aabbMax);
    }
    
    imageStore(upsampledOutput, outputCoord, color);
}
)";

static const char* FSR2_VK_RCAS_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0) uniform sampler2D upsampledTexture;
layout(binding = 1, r32) uniform writeonly uimage2D outputTexture;

layout(push_constant) uniform RCASParams {
    vec2 outputSize;
    float sharpness;
} params;

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(params.outputSize.x) || coord.y >= int(params.outputSize.y)) {
        return;
    }
    
    if (params.sharpness <= 0.0) {
        vec4 color = texelFetch(upsampledTexture, coord, 0);
        imageStore(outputTexture, coord, color);
        return;
    }
    
    vec4 e = texelFetch(upsampledTexture, coord, 0);
    vec4 b = texelFetch(upsampledTexture, coord + ivec2(0, -1), 0);
    vec4 d = texelFetch(upsampledTexture, coord + ivec2(-1, 0), 0);
    vec4 f = texelFetch(upsampledTexture, coord + ivec2(1, 0), 0);
    vec4 h = texelFetch(upsampledTexture, coord + ivec2(0, 1), 0);
    
    vec3 minRGB = min(min(b.rgb, d.rgb), min(f.rgb, h.rgb));
    vec3 maxRGB = max(max(b.rgb, d.rgb), max(f.rgb, h.rgb));
    
    float sharpnessScale = exp2(-params.sharpness * 2.0);
    
    vec3 blur = (b.rgb + d.rgb + e.rgb + f.rgb + h.rgb) * 0.2;
    vec3 sharpened = e.rgb + (e.rgb - blur) * params.sharpness;
    
    sharpened = clamp(sharpened, minRGB, maxRGB);
    sharpened = clamp(sharpened, 0.0, 1.0);
    
    imageStore(outputTexture, coord, vec4(sharpened, e.a));
}
)";

static const char* FSR2_VK_LUMINANCE_SHADER = R"(
#version 450
#extension GL_EXT_shader_explicit_arithmetic_types : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D colorTexture;
layout(binding = 1, r32) uniform writeonly uimage2D luminanceOutput;

layout(push_constant) uniform LuminanceParams {
    vec2 renderSize;
} params;

shared float sharedLuminance[64];

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    uint localIndex = gl_LocalInvocationID.y * 8 + gl_LocalInvocationID.x;
    
    float luminance = 0.0;
    
    if (coord.x < int(params.renderSize.x) && coord.y < int(params.renderSize.y)) {
        vec4 color = texelFetch(colorTexture, coord, 0);
        luminance = dot(color.rgb, vec3(0.2126, 0.7152, 0.0722));
    }
    
    sharedLuminance[localIndex] = luminance;
    barrier();
    
    if (gl_LocalInvocationIndex == 0) {
        float sum = 0.0;
        for (int i = 0; i < 64; i++) {
            sum += sharedLuminance[i];
        }
        float avgLuminance = sum / 64.0;
        
        ivec2 outputCoord = ivec2(gl_WorkGroupID.xy);
        imageStore(luminanceOutput, outputCoord, vec4(avgLuminance, 0.0, 0.0, 1.0));
    }
}
)";

static VkResult CreateShaderModule(VkDevice device, const char* code, VkShaderModule* outModule) {
    if (!device || !code || !outModule) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    size_t codeSize = strlen(code);
    if (codeSize == 0) {
        FSR2_VK_LOG_ERROR("CreateShaderModule: empty shader code");
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    std::vector<uint32_t> spirv;
    std::string errorMsg;

    bool compileSuccess = fsr3::ShaderCompiler::getInstance().compileGLSLToSPIRV(
        std::string(code),
        VK_SHADER_STAGE_COMPUTE_BIT,
        spirv
    );

    if (!compileSuccess || spirv.empty()) {
        FSR2_VK_LOG_ERROR("CreateShaderModule: GLSL compilation failed: %s", errorMsg.c_str());
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    VkShaderModuleCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirv.size() * sizeof(uint32_t);
    createInfo.pCode = spirv.data();

    VkResult result = vkCreateShaderModule(device, &createInfo, nullptr, outModule);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateShaderModule: vkCreateShaderModule failed: %d", result);
        return result;
    }

    FSR2_VK_LOG_DEBUG("CreateShaderModule: compiled %zu SPIR-V words", spirv.size());
    return VK_SUCCESS;
}

static VkResult CreateVulkanTexture(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    VkImageUsageFlags usage,
    FSR2VkTexture* outTexture
) {
    if (!device || !physicalDevice || !outTexture) {
        FSR2_VK_LOG_ERROR("CreateVulkanTexture: Invalid parameters");
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    if (width == 0 || height == 0) {
        FSR2_VK_LOG_ERROR("CreateVulkanTexture: Invalid dimensions %ux%u", width, height);
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    memset(outTexture, 0, sizeof(FSR2VkTexture));
    outTexture->width = width;
    outTexture->height = height;
    outTexture->format = format;
    outTexture->mipLevels = 1;
    outTexture->layout = VK_IMAGE_LAYOUT_UNDEFINED;
    
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    
    VkResult result = vkCreateImage(device, &imageInfo, nullptr, &outTexture->image);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateVulkanTexture: vkCreateImage failed: %d", result);
        return result;
    }
    
    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, outTexture->image, &memRequirements);
    
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);
    
    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & requiredFlags) == requiredFlags) {
            memoryTypeIndex = i;
            break;
        }
    }
    
    if (memoryTypeIndex == UINT32_MAX) {
        FSR2_VK_LOG_ERROR("CreateVulkanTexture: Failed to find suitable memory type");
        vkDestroyImage(device, outTexture->image, nullptr);
        outTexture->image = VK_NULL_HANDLE;
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;
    
    result = vkAllocateMemory(device, &allocInfo, nullptr, &outTexture->memory);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateVulkanTexture: vkAllocateMemory failed: %d", result);
        vkDestroyImage(device, outTexture->image, nullptr);
        outTexture->image = VK_NULL_HANDLE;
        return result;
    }
    
    result = vkBindImageMemory(device, outTexture->image, outTexture->memory, 0);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateVulkanTexture: vkBindImageMemory failed: %d", result);
        vkFreeMemory(device, outTexture->memory, nullptr);
        vkDestroyImage(device, outTexture->image, nullptr);
        outTexture->image = VK_NULL_HANDLE;
        outTexture->memory = VK_NULL_HANDLE;
        return result;
    }
    
    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = outTexture->image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    
    result = vkCreateImageView(device, &viewInfo, nullptr, &outTexture->view);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateVulkanTexture: vkCreateImageView failed: %d", result);
        vkFreeMemory(device, outTexture->memory, nullptr);
        vkDestroyImage(device, outTexture->image, nullptr);
        outTexture->image = VK_NULL_HANDLE;
        outTexture->memory = VK_NULL_HANDLE;
        return result;
    }
    
    return VK_SUCCESS;
}

static void DestroyVulkanTexture(VkDevice device, FSR2VkTexture* texture) {
    if (!device || !texture) return;
    
    if (texture->view != VK_NULL_HANDLE) {
        vkDestroyImageView(device, texture->view, nullptr);
        texture->view = VK_NULL_HANDLE;
    }
    if (texture->memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, texture->memory, nullptr);
        texture->memory = VK_NULL_HANDLE;
    }
    if (texture->image != VK_NULL_HANDLE) {
        vkDestroyImage(device, texture->image, nullptr);
        texture->image = VK_NULL_HANDLE;
    }
}

static VkResult CreateVulkanBuffer(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    FSR2VkBuffer* outBuffer
) {
    if (!device || !physicalDevice || !outBuffer) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    memset(outBuffer, 0, sizeof(FSR2VkBuffer));
    outBuffer->size = size;
    
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    VkResult result = vkCreateBuffer(device, &bufferInfo, nullptr, &outBuffer->buffer);
    if (result != VK_SUCCESS) {
        return result;
    }
    
    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, outBuffer->buffer, &memRequirements);
    
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);
    
    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & requiredFlags) == requiredFlags) {
            memoryTypeIndex = i;
            break;
        }
    }
    
    if (memoryTypeIndex == UINT32_MAX) {
        requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if ((memRequirements.memoryTypeBits & (1 << i)) &&
                (memProperties.memoryTypes[i].propertyFlags & requiredFlags) == requiredFlags) {
                memoryTypeIndex = i;
                break;
            }
        }
    }
    
    if (memoryTypeIndex == UINT32_MAX) {
        vkDestroyBuffer(device, outBuffer->buffer, nullptr);
        outBuffer->buffer = VK_NULL_HANDLE;
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;
    
    result = vkAllocateMemory(device, &allocInfo, nullptr, &outBuffer->memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device, outBuffer->buffer, nullptr);
        outBuffer->buffer = VK_NULL_HANDLE;
        return result;
    }
    
    result = vkBindBufferMemory(device, outBuffer->buffer, outBuffer->memory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(device, outBuffer->memory, nullptr);
        vkDestroyBuffer(device, outBuffer->buffer, nullptr);
        outBuffer->buffer = VK_NULL_HANDLE;
        outBuffer->memory = VK_NULL_HANDLE;
        return result;
    }
    
    result = vkMapMemory(device, outBuffer->memory, 0, size, 0, &outBuffer->mapped);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_WARN("CreateVulkanBuffer: vkMapMemory failed, using staging buffer");
    }
    
    return VK_SUCCESS;
}

static void DestroyVulkanBuffer(VkDevice device, FSR2VkBuffer* buffer) {
    if (!device || !buffer) return;
    
    if (buffer->mapped) {
        vkUnmapMemory(device, buffer->memory);
        buffer->mapped = nullptr;
    }
    if (buffer->memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, buffer->memory, nullptr);
        buffer->memory = VK_NULL_HANDLE;
    }
    if (buffer->buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, buffer->buffer, nullptr);
        buffer->buffer = VK_NULL_HANDLE;
    }
}

static VkResult TransitionImageLayout(
    VkCommandBuffer cmd,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkPipelineStageFlags srcStage,
    VkPipelineStageFlags dstStage
) {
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
    
    switch (oldLayout) {
        case VK_IMAGE_LAYOUT_UNDEFINED:
            barrier.srcAccessMask = 0;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            break;
        default:
            barrier.srcAccessMask = 0;
            break;
    }
    
    switch (newLayout) {
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            break;
        case VK_IMAGE_LAYOUT_GENERAL:
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            break;
        default:
            barrier.dstAccessMask = 0;
            break;
    }
    
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    
    return VK_SUCCESS;
}

static VkResult CreateComputePipeline(
    VkDevice device,
    const char* shaderCode,
    VkPipelineLayout layout,
    VkPipeline* outPipeline
) {
    if (!device || !shaderCode || !layout || !outPipeline) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkShaderModule shaderModule;
    VkResult result = CreateShaderModule(device, shaderCode, &shaderModule);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateComputePipeline: Failed to create shader module");
        return result;
    }
    
    VkPipelineShaderStageCreateInfo shaderStage = {};
    shaderStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    shaderStage.module = shaderModule;
    shaderStage.pName = "main";
    
    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = shaderStage;
    pipelineInfo.layout = layout;
    
    result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, outPipeline);
    
    vkDestroyShaderModule(device, shaderModule, nullptr);
    
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateComputePipeline: vkCreateComputePipelines failed: %d", result);
    }
    
    return result;
}

static VkResult CreateDescriptorSetLayout(
    VkDevice device,
    uint32_t bindingCount,
    const VkDescriptorSetLayoutBinding* bindings,
    VkDescriptorSetLayout* outLayout
) {
    if (!device || !bindings || !outLayout) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = bindingCount;
    layoutInfo.pBindings = bindings;
    
    VkResult result = vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, outLayout);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateDescriptorSetLayout: vkCreateDescriptorSetLayout failed: %d", result);
    }
    
    return result;
}

static VkResult CreateDescriptorPool(
    VkDevice device,
    uint32_t maxSets,
    uint32_t poolSizeCount,
    const VkDescriptorPoolSize* poolSizes,
    VkDescriptorPool* outPool
) {
    if (!device || !poolSizes || !outPool) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = maxSets;
    poolInfo.poolSizeCount = poolSizeCount;
    poolInfo.pPoolSizes = poolSizes;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    
    VkResult result = vkCreateDescriptorPool(device, &poolInfo, nullptr, outPool);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreateDescriptorPool: vkCreateDescriptorPool failed: %d", result);
    }
    
    return result;
}

static VkResult AllocateDescriptorSet(
    VkDevice device,
    VkDescriptorPool pool,
    VkDescriptorSetLayout layout,
    VkDescriptorSet* outSet
) {
    if (!device || pool == VK_NULL_HANDLE || layout == VK_NULL_HANDLE || !outSet) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkDescriptorSetAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = pool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &layout;
    
    VkResult result = vkAllocateDescriptorSets(device, &allocInfo, outSet);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("AllocateDescriptorSet: vkAllocateDescriptorSets failed: %d", result);
    }
    
    return result;
}

static VkResult CreatePipelineLayout(
    VkDevice device,
    uint32_t setLayoutCount,
    const VkDescriptorSetLayout* setLayouts,
    uint32_t pushConstantRangeCount,
    const VkPushConstantRange* pushConstantRanges,
    VkPipelineLayout* outLayout
) {
    if (!device || !outLayout) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = setLayoutCount;
    layoutInfo.pSetLayouts = setLayouts;
    layoutInfo.pushConstantRangeCount = pushConstantRangeCount;
    layoutInfo.pPushConstantRanges = pushConstantRanges;
    
    VkResult result = vkCreatePipelineLayout(device, &layoutInfo, nullptr, outLayout);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("CreatePipelineLayout: vkCreatePipelineLayout failed: %d", result);
    }
    
    return result;
}

static uint32_t FindMemoryType(
    VkPhysicalDevice physicalDevice,
    uint32_t typeFilter,
    VkMemoryPropertyFlags properties
) {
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

static VkResult CreateFSR2Pipeline(
    VkDevice device,
    const char* shaderCode,
    uint32_t bindingCount,
    const VkDescriptorSetLayoutBinding* bindings,
    FSR2VkPipeline* outPipeline
) {
    if (!device || !shaderCode || !outPipeline) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    
    *outPipeline = FSR2VkPipeline{};

    VkResult result = CreateDescriptorSetLayout(device, bindingCount, bindings, &outPipeline->descriptorSetLayout);
    if (result != VK_SUCCESS) {
        return result;
    }
    
    VkPushConstantRange pushConstantRange = {};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = FSR2_VK_PUSH_CONSTANT_SIZE;
    
    result = CreatePipelineLayout(device, 1, &outPipeline->descriptorSetLayout, 1, &pushConstantRange, &outPipeline->layout);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device, outPipeline->descriptorSetLayout, nullptr);
        return result;
    }
    
    VkDescriptorPoolSize poolSizes[2] = {};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[0].descriptorCount = bindingCount * FSR2_VK_MAX_DESCRIPTOR_SETS;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[1].descriptorCount = bindingCount * FSR2_VK_MAX_DESCRIPTOR_SETS;
    
    result = CreateDescriptorPool(device, FSR2_VK_MAX_DESCRIPTOR_SETS, 2, poolSizes, &outPipeline->descriptorPool);
    if (result != VK_SUCCESS) {
        vkDestroyPipelineLayout(device, outPipeline->layout, nullptr);
        vkDestroyDescriptorSetLayout(device, outPipeline->descriptorSetLayout, nullptr);
        return result;
    }
    
    result = CreateComputePipeline(device, shaderCode, outPipeline->layout, &outPipeline->pipeline);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorPool(device, outPipeline->descriptorPool, nullptr);
        vkDestroyPipelineLayout(device, outPipeline->layout, nullptr);
        vkDestroyDescriptorSetLayout(device, outPipeline->descriptorSetLayout, nullptr);
        return result;
    }
    
    return VK_SUCCESS;
}

static void DestroyFSR2Pipeline(VkDevice device, FSR2VkPipeline* pipeline) {
    if (!device || !pipeline) return;
    
    if (pipeline->pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, pipeline->pipeline, nullptr);
    }
    for (auto& set : pipeline->descriptorSets) {
        if (set != VK_NULL_HANDLE) {
            vkFreeDescriptorSets(device, pipeline->descriptorPool, 1, &set);
        }
    }
    if (pipeline->descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, pipeline->descriptorPool, nullptr);
    }
    if (pipeline->layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, pipeline->layout, nullptr);
    }
    if (pipeline->descriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, pipeline->descriptorSetLayout, nullptr);
    }

    *pipeline = FSR2VkPipeline{};
}

FSR3Result FSR2_Vk_Initialize(const FSR3InitParams* params, FSR3Context* outContext) {
    if (!params || !outContext) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Invalid parameters");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    if (!params->device || !params->physicalDevice) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Vulkan device handles are required");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    if (params->renderWidth == 0 || params->renderHeight == 0 ||
        params->outputWidth == 0 || params->outputHeight == 0) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Invalid dimensions: %ux%u -> %ux%u",
            params->renderWidth, params->renderHeight,
            params->outputWidth, params->outputHeight);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2_VK_LOG_INFO("Initializing FSR2 Vulkan: %ux%u -> %ux%u",
        params->renderWidth, params->renderHeight,
        params->outputWidth, params->outputHeight);
    
    FSR2VkContextInternal* ctx = new FSR2VkContextInternal{};

    ctx->device = (VkDevice)params->device;
    ctx->physicalDevice = (VkPhysicalDevice)params->physicalDevice;
    
    fsr3::ShaderCompiler::getInstance().initialize(ctx->device);
    
    ctx->renderWidth = params->renderWidth;
    ctx->renderHeight = params->renderHeight;
    ctx->outputWidth = params->outputWidth;
    ctx->outputHeight = params->outputHeight;
    ctx->sharpness = params->sharpness > 0 ? params->sharpness : FSR2_VK_DEFAULT_SHARPNESS;
    ctx->qualityMode = FSR3_QUALITY_QUALITY;
    ctx->motionVectorScale[0] = 1.0f;
    ctx->motionVectorScale[1] = 1.0f;
    ctx->depthInverted = params->enableDepthInverted != 0;
    ctx->depthInfinite = params->enableDepthInfinite != 0;
    ctx->nearPlane = params->nearPlane > 0 ? params->nearPlane : 0.05f;
    ctx->farPlane = params->farPlane > 0 ? params->farPlane : 1000.0f;
    ctx->frameIndex = 0;
    ctx->currentHistoryIndex = 0;
    ctx->historyCount = 0;
    ctx->resetHistory = true;
    ctx->useAsyncCompute = false;
    ctx->enableDebug = params->flags & FSR3_INIT_FLAG_ENABLE_DEBUG;
    
    VkResult result = VK_SUCCESS;
    
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = 0;
    
    result = vkCreateCommandPool(ctx->device, &poolInfo, nullptr, &ctx->commandPool);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create command pool: %d", result);
        delete ctx;
        return FSR3_ERROR_INTERNAL;
    }
    
    VkSemaphoreCreateInfo semInfo = {};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    
    result = vkCreateSemaphore(ctx->device, &semInfo, nullptr, &ctx->renderCompleteSemaphore);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create render semaphore");
        vkDestroyCommandPool(ctx->device, ctx->commandPool, nullptr);
        delete ctx;
        return FSR3_ERROR_INTERNAL;
    }
    
    result = vkCreateSemaphore(ctx->device, &semInfo, nullptr, &ctx->computeCompleteSemaphore);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create compute semaphore");
        vkDestroySemaphore(ctx->device, ctx->renderCompleteSemaphore, nullptr);
        vkDestroyCommandPool(ctx->device, ctx->commandPool, nullptr);
        delete ctx;
        return FSR3_ERROR_INTERNAL;
    }
    
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    
    result = vkCreateFence(ctx->device, &fenceInfo, nullptr, &ctx->frameFence);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create fence");
        vkDestroySemaphore(ctx->device, ctx->computeCompleteSemaphore, nullptr);
        vkDestroySemaphore(ctx->device, ctx->renderCompleteSemaphore, nullptr);
        vkDestroyCommandPool(ctx->device, ctx->commandPool, nullptr);
        delete ctx;
        return FSR3_ERROR_INTERNAL;
    }
    
    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->renderWidth, ctx->renderHeight,
        VK_FORMAT_R16G16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->dilatedDepthTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create dilated depth texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->renderWidth, ctx->renderHeight,
        VK_FORMAT_R16G16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->dilatedMotionTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create dilated motion texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->renderWidth, ctx->renderHeight,
        VK_FORMAT_R16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->reconstructedPrevDepthTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create reconstructed depth texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->renderWidth, ctx->renderHeight,
        VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->lockInputTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create lock input texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->renderWidth, ctx->renderHeight,
        VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->lockStatusTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create lock status texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->renderWidth, ctx->renderHeight,
        VK_FORMAT_R16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->luminanceTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create luminance texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->outputWidth, ctx->outputHeight,
        VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->accumulatedTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create accumulated texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
        ctx->outputWidth, ctx->outputHeight,
        VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
        &ctx->upsampledTexture);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create upsampled texture");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }

    for (int i = 0; i < FSR2_VK_MAX_HISTORY_FRAMES; i++) {
        result = CreateVulkanTexture(ctx->device, ctx->physicalDevice,
            ctx->outputWidth, ctx->outputHeight,
            VK_FORMAT_R16G16B16A16_SFLOAT,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
            &ctx->history[i].colorTexture);
        if (result != VK_SUCCESS) {
            FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create history color texture %d", i);
            FSR2_Vk_Destroy((FSR3Context)ctx);
            return FSR3_ERROR_INTERNAL;
        }

        ctx->history[i].frameAge = -1;
        ctx->history[i].weight = 0.0f;
        ctx->history[i].valid = false;
    }
    
    VkDescriptorSetLayoutBinding accumulateBindings[6] = {};
    accumulateBindings[0].binding = 0;
    accumulateBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    accumulateBindings[0].descriptorCount = 1;
    accumulateBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    accumulateBindings[1].binding = 1;
    accumulateBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    accumulateBindings[1].descriptorCount = 1;
    accumulateBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    accumulateBindings[2].binding = 2;
    accumulateBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    accumulateBindings[2].descriptorCount = 1;
    accumulateBindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    accumulateBindings[3].binding = 3;
    accumulateBindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    accumulateBindings[3].descriptorCount = 1;
    accumulateBindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    accumulateBindings[4].binding = 4;
    accumulateBindings[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    accumulateBindings[4].descriptorCount = 1;
    accumulateBindings[4].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    accumulateBindings[5].binding = 5;
    accumulateBindings[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    accumulateBindings[5].descriptorCount = 1;
    accumulateBindings[5].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    
    result = CreateFSR2Pipeline(ctx->device, FSR2_VK_ACCUMULATE_SHADER, 6, accumulateBindings, &ctx->accumulatePipeline);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create accumulate pipeline");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }
    
    VkDescriptorSetLayoutBinding upsampleBindings[2] = {};
    upsampleBindings[0].binding = 0;
    upsampleBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    upsampleBindings[0].descriptorCount = 1;
    upsampleBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    upsampleBindings[1].binding = 1;
    upsampleBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    upsampleBindings[1].descriptorCount = 1;
    upsampleBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    
    result = CreateFSR2Pipeline(ctx->device, FSR2_VK_UPSAMPLE_SHADER, 2, upsampleBindings, &ctx->upsamplePipeline);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create upsample pipeline");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }
    
    VkDescriptorSetLayoutBinding rcasBindings[2] = {};
    rcasBindings[0].binding = 0;
    rcasBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    rcasBindings[0].descriptorCount = 1;
    rcasBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    rcasBindings[1].binding = 1;
    rcasBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    rcasBindings[1].descriptorCount = 1;
    rcasBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    
    result = CreateFSR2Pipeline(ctx->device, FSR2_VK_RCAS_SHADER, 2, rcasBindings, &ctx->rcasPipeline);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create RCAS pipeline");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }
    
    result = CreateVulkanBuffer(ctx->device, ctx->physicalDevice,
        256, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &ctx->constantBuffer);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Initialize: Failed to create constant buffer");
        FSR2_Vk_Destroy((FSR3Context)ctx);
        return FSR3_ERROR_INTERNAL;
    }
    
    ctx->initialized = true;
    *outContext = (FSR3Context)ctx;
    
    FSR2_VK_LOG_INFO("FSR2 Vulkan initialized successfully");
    return FSR3_OK;
}

void FSR2_Vk_Destroy(FSR3Context context) {
    if (!context) return;
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    
    FSR2_VK_LOG_INFO("Destroying FSR2 Vulkan context, total frames: %llu", ctx->totalFrames);
    
    if (ctx->device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(ctx->device);
    }
    
    DestroyFSR2Pipeline(ctx->device, &ctx->reconstructDepthPipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->dilateDepthPipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->dilateMotionPipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->depthClipPipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->lockPipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->accumulatePipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->upsamplePipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->rcasPipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->luminancePipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->luminancePyramidPipeline);
    DestroyFSR2Pipeline(ctx->device, &ctx->autogenerateReactivePipeline);
    
    DestroyVulkanTexture(ctx->device, &ctx->dilatedDepthTexture);
    DestroyVulkanTexture(ctx->device, &ctx->dilatedMotionTexture);
    DestroyVulkanTexture(ctx->device, &ctx->reconstructedPrevDepthTexture);
    DestroyVulkanTexture(ctx->device, &ctx->lockInputTexture);
    DestroyVulkanTexture(ctx->device, &ctx->lockStatusTexture);
    DestroyVulkanTexture(ctx->device, &ctx->luminanceTexture);
    DestroyVulkanTexture(ctx->device, &ctx->luminancePyramidTexture);
    DestroyVulkanTexture(ctx->device, &ctx->exposureTexture);
    DestroyVulkanTexture(ctx->device, &ctx->reactiveMaskTexture);
    DestroyVulkanTexture(ctx->device, &ctx->transparencyMaskTexture);
    DestroyVulkanTexture(ctx->device, &ctx->upsampledTexture);
    DestroyVulkanTexture(ctx->device, &ctx->accumulatedTexture);
    
    for (int i = 0; i < FSR2_VK_MAX_HISTORY_FRAMES; i++) {
        DestroyVulkanTexture(ctx->device, &ctx->history[i].colorTexture);
        DestroyVulkanTexture(ctx->device, &ctx->history[i].depthTexture);
        DestroyVulkanTexture(ctx->device, &ctx->history[i].motionVectorTexture);
    }
    
    DestroyVulkanBuffer(ctx->device, &ctx->constantBuffer);
    DestroyVulkanBuffer(ctx->device, &ctx->jitterBuffer);
    
    if (ctx->frameFence != VK_NULL_HANDLE) {
        vkDestroyFence(ctx->device, ctx->frameFence, nullptr);
    }
    if (ctx->computeCompleteSemaphore != VK_NULL_HANDLE) {
        vkDestroySemaphore(ctx->device, ctx->computeCompleteSemaphore, nullptr);
    }
    if (ctx->renderCompleteSemaphore != VK_NULL_HANDLE) {
        vkDestroySemaphore(ctx->device, ctx->renderCompleteSemaphore, nullptr);
    }
    if (ctx->commandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(ctx->device, ctx->commandPool, nullptr);
    }
    if (ctx->computeCommandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(ctx->device, ctx->computeCommandPool, nullptr);
    }
    
    ctx->initialized = false;
    delete ctx;
    
    FSR2_VK_LOG_INFO("FSR2 Vulkan context destroyed");
}

FSR3Result FSR2_Vk_Dispatch(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Dispatch: Invalid parameters");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    
    if (!ctx->initialized) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Dispatch: Context not initialized");
        return FSR3_ERROR_NOT_INITIALIZED;
    }
    
    std::lock_guard<std::mutex> lock(ctx->contextMutex);
    
    auto startTime = std::chrono::high_resolution_clock::now();
    
    ctx->jitterX = params->jitterX;
    ctx->jitterY = params->jitterY;
    
    if (params->resetHistory || ctx->resetHistory) {
        FSR2_Vk_ResetHistory(context);
        ctx->resetHistory = false;
    }
    
    VkCommandBufferAllocateInfo cmdAllocInfo = {};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = ctx->commandPool;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;
    
    VkCommandBuffer cmd;
    VkResult result = vkAllocateCommandBuffers(ctx->device, &cmdAllocInfo, &cmd);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_Dispatch: Failed to allocate command buffer");
        return FSR3_ERROR_INTERNAL;
    }
    
    VkCommandBufferBeginInfo cmdBeginInfo = {};
    cmdBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    cmdBeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    result = vkBeginCommandBuffer(cmd, &cmdBeginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmd);
        FSR2_VK_LOG_ERROR("FSR2_Vk_Dispatch: Failed to begin command buffer");
        return FSR3_ERROR_INTERNAL;
    }
    
    if (ctx->upsamplePipeline.pipeline != VK_NULL_HANDLE && ctx->upsampledTexture.image != VK_NULL_HANDLE) {
        TransitionImageLayout(cmd, ctx->upsampledTexture.image,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ctx->upsamplePipeline.pipeline);
        
        struct UpsamplePushConstants {
            float renderSize[2];
            float outputSize[2];
            float jitter[2];
            float sharpness;
        } pushConstants = {};
        
        pushConstants.renderSize[0] = (float)ctx->renderWidth;
        pushConstants.renderSize[1] = (float)ctx->renderHeight;
        pushConstants.outputSize[0] = (float)ctx->outputWidth;
        pushConstants.outputSize[1] = (float)ctx->outputHeight;
        pushConstants.jitter[0] = ctx->jitterX;
        pushConstants.jitter[1] = ctx->jitterY;
        pushConstants.sharpness = ctx->sharpness;
        
        vkCmdPushConstants(cmd, ctx->upsamplePipeline.layout,
            VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushConstants), &pushConstants);
        
        uint32_t groupCountX = (ctx->outputWidth + 15) / 16;
        uint32_t groupCountY = (ctx->outputHeight + 15) / 16;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        
        TransitionImageLayout(cmd, ctx->upsampledTexture.image,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    
    if (ctx->rcasPipeline.pipeline != VK_NULL_HANDLE && params->outputTexture) {
        VkImage outputImage = (VkImage)params->outputTexture;
        
        TransitionImageLayout(cmd, outputImage,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ctx->rcasPipeline.pipeline);
        
        struct RCASPushConstants {
            float outputSize[2];
            float sharpness;
        } rcasConstants = {};
        
        rcasConstants.outputSize[0] = (float)ctx->outputWidth;
        rcasConstants.outputSize[1] = (float)ctx->outputHeight;
        rcasConstants.sharpness = ctx->sharpness;
        
        vkCmdPushConstants(cmd, ctx->rcasPipeline.layout,
            VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(rcasConstants), &rcasConstants);
        
        uint32_t groupCountX = (ctx->outputWidth + 15) / 16;
        uint32_t groupCountY = (ctx->outputHeight + 15) / 16;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        
        TransitionImageLayout(cmd, outputImage,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    }
    
    result = vkEndCommandBuffer(cmd);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmd);
        FSR2_VK_LOG_ERROR("FSR2_Vk_Dispatch: Failed to end command buffer");
        return FSR3_ERROR_INTERNAL;
    }
    
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &ctx->computeCompleteSemaphore;
    
    result = vkQueueSubmit(ctx->graphicsQueue, 1, &submitInfo, ctx->frameFence);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmd);
        FSR2_VK_LOG_ERROR("FSR2_Vk_Dispatch: Failed to submit queue");
        return FSR3_ERROR_INTERNAL;
    }
    
    result = vkWaitForFences(ctx->device, 1, &ctx->frameFence, VK_TRUE, 1000000000);
    if (result != VK_SUCCESS) {
        FSR2_VK_LOG_WARN("FSR2_Vk_Dispatch: Fence wait timeout or error: %d", result);
    }
    
    vkResetFences(ctx->device, 1, &ctx->frameFence);
    vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmd);
    
    ctx->totalFrames++;
    ctx->frameIndex++;
    
    auto endTime = std::chrono::high_resolution_clock::now();
    float frameTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();
    ctx->lastFrameGpuTime = frameTime;
    ctx->totalExecutionTime += frameTime;
    ctx->averageExecutionTime = ctx->totalExecutionTime / ctx->totalFrames;
    
    return FSR3_OK;
}

FSR3Result FSR2_Vk_SetSharpness(FSR3Context context, float sharpness) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    ctx->sharpness = std::clamp(sharpness, 0.0f, 2.0f);
    
    FSR2_VK_LOG_DEBUG("Sharpness set to: %.2f", ctx->sharpness);
    return FSR3_OK;
}

FSR3Result FSR2_Vk_SetQualityMode(FSR3Context context, FSR3QualityMode mode) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    ctx->qualityMode = mode;
    
    FSR2_VK_LOG_DEBUG("Quality mode set to: %d", mode);
    return FSR3_OK;
}

FSR3Result FSR2_Vk_SetMotionVectorScale(FSR3Context context, float scaleX, float scaleY) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    ctx->motionVectorScale[0] = scaleX;
    ctx->motionVectorScale[1] = scaleY;
    
    FSR2_VK_LOG_DEBUG("Motion vector scale set to: %.2f, %.2f", scaleX, scaleY);
    return FSR3_OK;
}

FSR3Result FSR2_Vk_SetDepthConfig(FSR3Context context, bool inverted, bool infinite, float nearPlane, float farPlane) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    ctx->depthInverted = inverted;
    ctx->depthInfinite = infinite;
    ctx->nearPlane = nearPlane;
    ctx->farPlane = farPlane;
    
    FSR2_VK_LOG_DEBUG("Depth config: inverted=%d, infinite=%d, near=%.2f, far=%.2f",
        inverted, infinite, nearPlane, farPlane);
    return FSR3_OK;
}

FSR3Result FSR2_Vk_ResetHistory(FSR3Context context) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    
    for (int i = 0; i < FSR2_VK_MAX_HISTORY_FRAMES; i++) {
        ctx->history[i].frameAge = -1;
        ctx->history[i].weight = 0.0f;
        ctx->history[i].valid = false;
    }
    
    ctx->currentHistoryIndex = 0;
    ctx->historyCount = 0;
    ctx->frameIndex = 0;
    
    FSR2_VK_LOG_DEBUG("History reset");
    return FSR3_OK;
}

FSR3Result FSR2_Vk_GetStats(FSR3Context context, FSR3Stats* outStats) {
    if (!context || !outStats) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    
    outStats->totalFrames = ctx->totalFrames;
    outStats->averageExecutionTime = ctx->averageExecutionTime;
    outStats->lastFrameTime = ctx->lastFrameGpuTime;
    outStats->historyFrameCount = ctx->historyCount;
    
    return FSR3_OK;
}

uint32_t FSR2_Vk_GetVersion(void) {
    return FSR3_MAKE_VERSION(2, 0, 0);
}

FSR3Result FSR2_Vk_GetOptimalRenderSize(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
) {
    if (!outRenderWidth || !outRenderHeight) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    float scale = GetRenderScale(qualityMode);
    *outRenderWidth = (uint32_t)(outputWidth * scale);
    *outRenderHeight = (uint32_t)(outputHeight * scale);
    
    *outRenderWidth = (*outRenderWidth + 15) & ~15;
    *outRenderHeight = (*outRenderHeight + 15) & ~15;
    
    return FSR3_OK;
}

int FSR2_Vk_CheckSupport(VkPhysicalDevice physicalDevice) {
    if (!physicalDevice) {
        return 0;
    }
    
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    
    if (props.apiVersion < VK_API_VERSION_1_1) {
        FSR2_VK_LOG_INFO("FSR2 requires Vulkan 1.1+, current: %u.%u",
            VK_VERSION_MAJOR(props.apiVersion),
            VK_VERSION_MINOR(props.apiVersion));
        return 0;
    }
    
    uint32_t extensionCount = 0;
    VkResult result = vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
    if (result != VK_SUCCESS || extensionCount == 0) {
        return 1;
    }
    
    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());

    bool hasSubgroupOpsExt = false;
    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, "VK_KHR_shader_subgroup_extended_types") == 0) {
            hasSubgroupOpsExt = true;
            break;
        }
    }
    (void)hasSubgroupOpsExt;

    VkPhysicalDeviceSubgroupProperties subgroupProps = {};
    subgroupProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
    
    VkPhysicalDeviceProperties2 props2 = {};
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props2.pNext = &subgroupProps;
    
    vkGetPhysicalDeviceProperties2(physicalDevice, &props2);
    
    VkSubgroupFeatureFlags requiredFlags = 
        VK_SUBGROUP_FEATURE_BASIC_BIT |
        VK_SUBGROUP_FEATURE_VOTE_BIT |
        VK_SUBGROUP_FEATURE_ARITHMETIC_BIT |
        VK_SUBGROUP_FEATURE_BALLOT_BIT;
    
    bool hasSubgroupSupport = (subgroupProps.supportedOperations & requiredFlags) == requiredFlags;
    
    if (!hasSubgroupSupport) {
        FSR2_VK_LOG_INFO("FSR2 benefits from subgroup operations, but they are not fully supported");
    }
    
    return 1;
}

FSR3Result FSR2_Vk_ReprojectMotionVectors(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    if (!ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }
    
    if (ctx->dilateMotionPipeline.pipeline == VK_NULL_HANDLE && ctx->dilateDepthPipeline.pipeline == VK_NULL_HANDLE) {
        FSR2_VK_LOG_DEBUG("FSR2_Vk_ReprojectMotionVectors: dilation pipelines not created, skipping");
        return FSR3_OK;
    }
    
    if (!params->commandBuffer && ctx->commandPool == VK_NULL_HANDLE) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_ReprojectMotionVectors: no command buffer available");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    VkCommandBuffer cmd = (VkCommandBuffer)params->commandBuffer;
    bool needAllocCmd = false;
    
    if (!cmd) {
        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = ctx->commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;
        
        VkResult allocResult = vkAllocateCommandBuffers(ctx->device, &allocInfo, &cmd);
        if (allocResult != VK_SUCCESS) {
            FSR2_VK_LOG_ERROR("FSR2_Vk_ReprojectMotionVectors: failed to allocate command buffer");
            return FSR3_ERROR_OUT_OF_MEMORY;
        }
        needAllocCmd = true;
        
        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &beginInfo);
    }
    
    if (params->motionVectors && ctx->dilatedMotionTexture.image != VK_NULL_HANDLE) {
        VkImage mvImage = (VkImage)params->motionVectors;
        
        TransitionImageLayout(cmd, mvImage,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        
        TransitionImageLayout(cmd, ctx->dilatedMotionTexture.image,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ctx->dilateMotionPipeline.pipeline);
        
        struct DilateMVPushConstants {
            float renderSize[2];
            float motionSize[2];
            float dilateRadius;
        } mvPushConstants = {};
        
        mvPushConstants.renderSize[0] = (float)ctx->renderWidth;
        mvPushConstants.renderSize[1] = (float)ctx->renderHeight;
        mvPushConstants.motionSize[0] = ctx->motionVectorScale[0];
        mvPushConstants.motionSize[1] = ctx->motionVectorScale[1];
        mvPushConstants.dilateRadius = 1.0f;
        
        vkCmdPushConstants(cmd, ctx->dilateMotionPipeline.layout,
            VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(mvPushConstants), &mvPushConstants);
        
        uint32_t groupCountX = (ctx->renderWidth + 15) / 16;
        uint32_t groupCountY = (ctx->renderHeight + 15) / 16;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        
        TransitionImageLayout(cmd, ctx->dilatedMotionTexture.image,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    
    if (params->depthTexture && ctx->dilatedDepthTexture.image != VK_NULL_HANDLE) {
        VkImage depthImage = (VkImage)params->depthTexture;
        
        TransitionImageLayout(cmd, depthImage,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        
        TransitionImageLayout(cmd, ctx->dilatedDepthTexture.image,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ctx->dilateDepthPipeline.pipeline);
        
        struct DilateDepthPushConstants {
            float renderSize[2];
            float depthSize[2];
            float dilateRadius;
            float nearPlane;
            float farPlane;
            int depthInverted;
            int depthInfinite;
        } depthPushConstants = {};
        
        depthPushConstants.renderSize[0] = (float)ctx->renderWidth;
        depthPushConstants.renderSize[1] = (float)ctx->renderHeight;
        depthPushConstants.depthSize[0] = (float)ctx->renderWidth;
        depthPushConstants.depthSize[1] = (float)ctx->renderHeight;
        depthPushConstants.dilateRadius = 1.0f;
        depthPushConstants.nearPlane = ctx->nearPlane;
        depthPushConstants.farPlane = ctx->farPlane;
        depthPushConstants.depthInverted = ctx->depthInverted ? 1 : 0;
        depthPushConstants.depthInfinite = ctx->depthInfinite ? 1 : 0;
        
        vkCmdPushConstants(cmd, ctx->dilateDepthPipeline.layout,
            VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(depthPushConstants), &depthPushConstants);
        
        uint32_t groupCountX = (ctx->renderWidth + 15) / 16;
        uint32_t groupCountY = (ctx->renderHeight + 15) / 16;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        
        TransitionImageLayout(cmd, ctx->dilatedDepthTexture.image,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    
    if (needAllocCmd) {
        vkEndCommandBuffer(cmd);
        
        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(ctx->device, &fenceInfo, nullptr, &fence);
        vkQueueSubmit(ctx->graphicsQueue, 1, &submitInfo, fence);
        vkWaitForFences(ctx->device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(ctx->device, fence, nullptr);
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmd);
    }
    
    return FSR3_OK;
}

FSR3Result FSR2_Vk_TemporalAccumulate(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    if (!ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }
    
    if (ctx->accumulatePipeline.pipeline == VK_NULL_HANDLE) {
        FSR2_VK_LOG_WARN("FSR2_Vk_TemporalAccumulate: accumulate pipeline not created");
        return FSR3_ERROR_NOT_INITIALIZED;
    }
    
    if (!params->commandBuffer && ctx->commandPool == VK_NULL_HANDLE) {
        FSR2_VK_LOG_ERROR("FSR2_Vk_TemporalAccumulate: no command buffer available");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    
    VkCommandBuffer cmd = (VkCommandBuffer)params->commandBuffer;
    bool needAllocCmd = false;
    
    if (!cmd) {
        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = ctx->commandPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;
        
        VkResult allocResult = vkAllocateCommandBuffers(ctx->device, &allocInfo, &cmd);
        if (allocResult != VK_SUCCESS) {
            FSR2_VK_LOG_ERROR("FSR2_Vk_TemporalAccumulate: failed to allocate command buffer: %d", allocResult);
            return FSR3_ERROR_OUT_OF_MEMORY;
        }
        needAllocCmd = true;
        
        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &beginInfo);
    }
    
    if (ctx->accumulatedTexture.image != VK_NULL_HANDLE && params->colorTexture) {
        VkImage inputImage = (VkImage)params->colorTexture;
        
        TransitionImageLayout(cmd, inputImage,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        
        if (ctx->history[0].colorTexture.image != VK_NULL_HANDLE) {
            TransitionImageLayout(cmd, ctx->history[0].colorTexture.image,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }
        
        if (ctx->accumulatedTexture.image != VK_NULL_HANDLE) {
            TransitionImageLayout(cmd, ctx->accumulatedTexture.image,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }
        
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, ctx->accumulatePipeline.pipeline);
        
        struct AccumulatePushConstants {
            float renderSize[2];
            float outputSize[2];
            float jitter[2];
            float motionScale[2];
            float deltaTime;
            float nearPlane;
            float farPlane;
            int frameIndex;
            int resetHistory;
        } pushConstants = {};
        
        pushConstants.renderSize[0] = (float)ctx->renderWidth;
        pushConstants.renderSize[1] = (float)ctx->renderHeight;
        pushConstants.outputSize[0] = (float)ctx->outputWidth;
        pushConstants.outputSize[1] = (float)ctx->outputHeight;
        pushConstants.jitter[0] = ctx->jitterX;
        pushConstants.jitter[1] = ctx->jitterY;
        pushConstants.motionScale[0] = ctx->motionVectorScale[0];
        pushConstants.motionScale[1] = ctx->motionVectorScale[1];
        pushConstants.deltaTime = 0.016f;
        pushConstants.nearPlane = ctx->nearPlane;
        pushConstants.farPlane = ctx->farPlane;
        pushConstants.frameIndex = ctx->frameIndex;
        pushConstants.resetHistory = ctx->resetHistory ? 1 : 0;
        
        vkCmdPushConstants(cmd, ctx->accumulatePipeline.layout,
            VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushConstants), &pushConstants);
        
        uint32_t groupCountX = (ctx->outputWidth + 7) / 8;
        uint32_t groupCountY = (ctx->outputHeight + 7) / 8;
        vkCmdDispatch(cmd, groupCountX, groupCountY, 1);
        
        if (ctx->accumulatedTexture.image != VK_NULL_HANDLE) {
            TransitionImageLayout(cmd, ctx->accumulatedTexture.image,
                VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }
    }
    
    if (needAllocCmd) {
        vkEndCommandBuffer(cmd);
        
        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(ctx->device, &fenceInfo, nullptr, &fence);
        VkResult submitResult = vkQueueSubmit(ctx->graphicsQueue, 1, &submitInfo, fence);
        if (submitResult != VK_SUCCESS) {
            vkDestroyFence(ctx->device, fence, nullptr);
            FSR2_VK_LOG_ERROR("FSR2_Vk_TemporalAccumulate: failed to submit queue: %d", submitResult);
            vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmd);
            return FSR3_ERROR_INTERNAL;
        }
        
        vkWaitForFences(ctx->device, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(ctx->device, fence, nullptr);
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmd);
    }
    
    ctx->frameIndex++;
    return FSR3_OK;
}

FSR3Result FSR2_Vk_Upsample(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    if (!ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }
    return FSR3_OK;
}

FSR3Result FSR2_Vk_RCAS(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    if (!ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }
    return FSR3_OK;
}

void FSR2_Vk_CalculateJitter(FSR3Context context, int frameIndex, float* outJitterX, float* outJitterY) {
    if (!context || !outJitterX || !outJitterY) {
        if (outJitterX) *outJitterX = 0.0f;
        if (outJitterY) *outJitterY = 0.0f;
        return;
    }
    
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    
    int phaseCount = ctx->jitterPhaseCount > 0 ? ctx->jitterPhaseCount : 8;
    int phase = frameIndex % phaseCount;
    
    *outJitterX = HaltonSequence(phase + 1, 2) - 0.5f;
    *outJitterY = HaltonSequence(phase + 1, 3) - 0.5f;
    
    float jitterScale = 1.0f / (float)ctx->renderWidth;
    *outJitterX *= jitterScale;
    *outJitterY *= jitterScale;
}

FSR3Result FSR2_Vk_GetOptimalSettings(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
) {
    return FSR2_Vk_GetOptimalRenderSize(outputWidth, outputHeight, qualityMode, outRenderWidth, outRenderHeight);
}

int FSR2_Vk_IsFeatureSupported(int feature) {
    switch (feature) {
        case 0: return 1;
        case 1: return 1;
        case 2: return 1;
        default: return 0;
    }
}
