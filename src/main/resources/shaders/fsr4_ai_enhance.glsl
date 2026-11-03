#version 450 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0, rgba16f) uniform image2D u_InputImage;
layout(binding = 1, rg16f) uniform image2D u_MotionVectors;
layout(binding = 2, r32f) uniform image2D u_DepthBuffer;
layout(binding = 3, rgba16f) uniform image2D u_OutputImage;

layout(std430, binding = 0) buffer AIModelWeights {
    float weights[];
};

uniform vec2 u_Resolution;
uniform float u_Sharpness;
uniform float u_DeltaTime;
uniform int u_ModelLoaded;

const float MOTION_VECTOR_MAX = 10.0;
const float MOTION_SHARPNESS_FACTOR = 0.5;
const float DEPTH_EDGE_CENTER = 0.5;
const float DEPTH_EDGE_RANGE = 0.2;
const float DEPTH_NEAR_LIMIT = 0.5;
const float DEPTH_FAR_LIMIT = 1.0;

const float PI = 3.14159265359;
const int KERNEL_SIZE = 3;

const int LAYER1_IN = 3;
const int LAYER1_OUT = 32;
const int LAYER2_IN = 32;
const int LAYER2_OUT = 32;
const int LAYER3_IN = 32;
const int LAYER3_OUT = 16;
const int LAYER4_IN = 16;
const int LAYER4_OUT = 3;

const int LAYER1_WEIGHTS = LAYER1_IN * LAYER1_OUT * KERNEL_SIZE * KERNEL_SIZE;
const int LAYER1_BIASES = LAYER1_OUT;
const int LAYER2_WEIGHTS = LAYER2_IN * LAYER2_OUT;
const int LAYER2_BIASES = LAYER2_OUT;
const int LAYER3_WEIGHTS = LAYER3_IN * LAYER3_OUT;
const int LAYER3_BIASES = LAYER3_OUT;
const int LAYER4_WEIGHTS = LAYER4_IN * LAYER4_OUT;
const int LAYER4_BIASES = LAYER4_OUT;

const int TOTAL_WEIGHTS = LAYER1_WEIGHTS + LAYER1_BIASES + LAYER2_WEIGHTS + LAYER2_BIASES +
                          LAYER3_WEIGHTS + LAYER3_BIASES + LAYER4_WEIGHTS + LAYER4_BIASES;

const int WEIGHT_OFFSET_LAYER1 = 0;
const int WEIGHT_OFFSET_LAYER2 = WEIGHT_OFFSET_LAYER1 + LAYER1_WEIGHTS + LAYER1_BIASES;
const int WEIGHT_OFFSET_LAYER3 = WEIGHT_OFFSET_LAYER2 + LAYER2_WEIGHTS + LAYER2_BIASES;
const int WEIGHT_OFFSET_LAYER4 = WEIGHT_OFFSET_LAYER3 + LAYER3_WEIGHTS + LAYER3_BIASES;

float leakyReLU(float x, float alpha) {
    return x > 0.0 ? x : alpha * x;
}

float gelu(float x) {
    return 0.5 * x * (1.0 + tanh(sqrt(2.0 / PI) * (x + 0.044715 * x * x * x)));
}

void getPixelNeighborhood(ivec2 center, out vec3 neighborhood[9]) {
    ivec2 inputSize = imageSize(u_InputImage);
    int idx = 0;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            ivec2 coords = clamp(center + ivec2(dx, dy), ivec2(0), inputSize - 1);
            neighborhood[idx] = imageLoad(u_InputImage, coords).rgb;
            idx++;
        }
    }
}

void layer1Convolution3x3(vec3 inputPixels[9], out float output[32]) {
    for (int ch = 0; ch < LAYER1_OUT; ch++) {
        float sum = 0.0;
        int weightBase = WEIGHT_OFFSET_LAYER1 + ch * LAYER1_IN * KERNEL_SIZE * KERNEL_SIZE;
        for (int i = 0; i < 9; i++) {
            for (int c = 0; c < LAYER1_IN; c++) {
                int weightIdx = weightBase + i * LAYER1_IN + c;
                if (weightIdx < weights.length()) {
                    sum += inputPixels[i][c] * weights[weightIdx];
                }
            }
        }
        int biasIdx = WEIGHT_OFFSET_LAYER1 + LAYER1_WEIGHTS + ch;
        if (biasIdx < weights.length()) {
            sum += weights[biasIdx];
        }
        output[ch] = leakyReLU(sum, 0.01);
    }
}

void layer2Convolution1x1(float inputFeatures[32], out float output[32]) {
    for (int ch = 0; ch < LAYER2_OUT; ch++) {
        float sum = 0.0;
        int weightBase = WEIGHT_OFFSET_LAYER2 + ch * LAYER2_IN;
        for (int c = 0; c < LAYER2_IN; c++) {
            int weightIdx = weightBase + c;
            if (weightIdx < weights.length()) {
                sum += inputFeatures[c] * weights[weightIdx];
            }
        }
        int biasIdx = WEIGHT_OFFSET_LAYER2 + LAYER2_WEIGHTS + ch;
        if (biasIdx < weights.length()) {
            sum += weights[biasIdx];
        }
        output[ch] = leakyReLU(sum, 0.01);
    }
}

void layer3Convolution1x1(float inputFeatures[32], out float output[16]) {
    for (int ch = 0; ch < LAYER3_OUT; ch++) {
        float sum = 0.0;
        int weightBase = WEIGHT_OFFSET_LAYER3 + ch * LAYER3_IN;
        for (int c = 0; c < LAYER3_IN; c++) {
            int weightIdx = weightBase + c;
            if (weightIdx < weights.length()) {
                sum += inputFeatures[c] * weights[weightIdx];
            }
        }
        int biasIdx = WEIGHT_OFFSET_LAYER3 + LAYER3_WEIGHTS + ch;
        if (biasIdx < weights.length()) {
            sum += weights[biasIdx];
        }
        output[ch] = leakyReLU(sum, 0.01);
    }
}

void layer4Convolution1x1(float inputFeatures[16], out vec3 output) {
    for (int ch = 0; ch < 3; ch++) {
        float sum = 0.0;
        int weightBase = WEIGHT_OFFSET_LAYER4 + ch * LAYER4_IN;
        for (int c = 0; c < LAYER4_IN; c++) {
            int weightIdx = weightBase + c;
            if (weightIdx < weights.length()) {
                sum += inputFeatures[c] * weights[weightIdx];
            }
        }
        int biasIdx = WEIGHT_OFFSET_LAYER4 + LAYER4_WEIGHTS + ch;
        if (biasIdx < weights.length()) {
            sum += weights[biasIdx];
        }
        output[ch] = gelu(sum);
    }
}

vec3 applyMotionAwareEnhancement(vec3 color, vec2 motionVector, float depth) {
    float motionMagnitude = length(motionVector);
    float motionWeight = smoothstep(0.0, MOTION_VECTOR_MAX, motionMagnitude);
    float adaptiveSharpness = u_Sharpness * (1.0 - motionWeight * MOTION_SHARPNESS_FACTOR);
    float depthEdge = abs(depth - DEPTH_EDGE_CENTER) * 2.0;
    float edgeWeight = smoothstep(DEPTH_EDGE_CENTER - DEPTH_EDGE_RANGE, 
                                  DEPTH_EDGE_CENTER + DEPTH_EDGE_RANGE, depthEdge);
    float depthWeight = 1.0 - smoothstep(DEPTH_NEAR_LIMIT, DEPTH_FAR_LIMIT, depth);
    return color * (1.0 + adaptiveSharpness * edgeWeight * depthWeight);
}

void main() {
    ivec2 coords = ivec2(gl_GlobalInvocationID.xy);
    ivec2 inputSize = imageSize(u_InputImage);
    ivec2 outputSize = imageSize(u_OutputImage);
    
    if (coords.x >= outputSize.x || coords.y >= outputSize.y) {
        return;
    }
    
    vec2 inputCoords = vec2(coords) * vec2(inputSize) / vec2(outputSize);
    ivec2 inputCoordsInt = ivec2(inputCoords);
    
    vec3 inputNeighborhood[9];
    getPixelNeighborhood(inputCoordsInt, inputNeighborhood);
    
    vec2 motionVector = imageLoad(u_MotionVectors, inputCoordsInt).rg;
    float depth = imageLoad(u_DepthBuffer, inputCoordsInt).r;
    
    vec3 originalColor = imageLoad(u_InputImage, inputCoordsInt).rgb;
    
    vec3 enhancedColor;
    
    if (u_ModelLoaded == 1) {
        float layer1Out[32];
        layer1Convolution3x3(inputNeighborhood, layer1Out);
        
        float layer2Out[32];
        layer2Convolution1x1(layer1Out, layer2Out);
        
        float layer3Out[16];
        layer3Convolution1x1(layer2Out, layer3Out);
        
        vec3 aiOutput;
        layer4Convolution1x1(layer3Out, aiOutput);
        
        enhancedColor = originalColor + aiOutput * u_Sharpness;
    } else {
        vec3 center = inputNeighborhood[4];
        vec3 neighbors = vec3(0.0);
        for (int i = 0; i < 9; i++) {
            if (i != 4) {
                neighbors += inputNeighborhood[i];
            }
        }
        neighbors /= 8.0;
        vec3 sharpened = center + (center - neighbors) * u_Sharpness * 2.0;
        enhancedColor = sharpened;
    }
    
    enhancedColor = applyMotionAwareEnhancement(enhancedColor, motionVector, depth);
    
    float originalLuminance = dot(originalColor, vec3(0.299, 0.587, 0.114));
    float enhancedLuminance = dot(enhancedColor, vec3(0.299, 0.587, 0.114));
    
    if (enhancedLuminance > 0.001) {
        float luminanceRatio = originalLuminance / enhancedLuminance;
        luminanceRatio = mix(1.0, luminanceRatio, 0.5);
        enhancedColor *= luminanceRatio;
    }
    
    enhancedColor = enhancedColor / (enhancedColor + vec3(1.0));
    enhancedColor = pow(enhancedColor, vec3(1.0 / 2.2));
    
    vec4 outputColor = vec4(enhancedColor, 1.0);
    imageStore(u_OutputImage, coords, outputColor);
}
