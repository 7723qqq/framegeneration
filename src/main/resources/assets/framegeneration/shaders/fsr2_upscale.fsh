#version 330 core

layout (location = 0) out vec4 FragColor;

uniform sampler2D u_InputColor;
uniform sampler2D u_InputDepth;
uniform sampler2D u_MotionVectors;
uniform sampler2D u_HistoryColor;
uniform sampler2D u_HistoryDepth;

uniform vec2 u_InputSize;
uniform vec2 u_OutputSize;
uniform float u_JitterX;
uniform float u_JitterY;
uniform int u_FrameIndex;

in vec2 TexCoord;

const float FSR2_EPSILON = 1e-6;
const float FSR2_LANCZOS_A = 2.0;
const float FSR2_HISTORY_WEIGHT = 0.95;
const float FSR2_LUMA_INSTABILITY_THRESHOLD = 0.1;

float rcp(float x) { return 1.0 / max(x, FSR2_EPSILON); }

vec3 rgbToYCoCg(vec3 rgb) {
    return vec3(
        rgb.r * 0.25 + rgb.g * 0.5 + rgb.b * 0.25,
        rgb.r * 0.5 - rgb.b * 0.5,
        rgb.r * -0.25 + rgb.g * 0.5 + rgb.b * -0.25
    );
}

vec3 yCoCgToRgb(vec3 ycocg) {
    return vec3(
        ycocg.x + ycocg.y - ycocg.z,
        ycocg.x + ycocg.z,
        ycocg.x - ycocg.y - ycocg.z
    );
}

float luminance(vec3 rgb) {
    return dot(rgb, vec3(0.2126, 0.7152, 0.0722));
}

// Lanczos2 kernel: sinc(x) * sinc(x/2), support radius = 2
float lanczos2(float x) {
    x = abs(x);
    if (x < FSR2_EPSILON) return 1.0;
    if (x >= FSR2_LANCZOS_A) return 0.0;
    float pix = x * 3.14159265;
    float pixOverA = pix / FSR2_LANCZOS_A;
    return (sin(pix) * sin(pixOverA)) / (pix * pixOverA);
}

// 4x4 Lanczos2 upsampling with jitter correction
vec3 lanczos2Upsample(vec2 outputUV) {
    vec2 inputTexelSize = 1.0 / u_InputSize;
    vec2 jitter = vec2(u_JitterX, u_JitterY) / u_OutputSize;

    // Map output UV to input space (with jitter removal)
    vec2 inputUV = outputUV - jitter;
    vec2 inputPos = inputUV * u_InputSize - 0.5;
    vec2 basePos = floor(inputPos);
    vec2 frac = inputPos - basePos;

    vec3 color = vec3(0.0);
    float totalWeight = 0.0;

    for (int y = -1; y <= 2; y++) {
        for (int x = -1; x <= 2; x++) {
            vec2 tapPos = basePos + vec2(x, y);
            vec2 tapUV = (tapPos + 0.5) * inputTexelSize;

            float w = lanczos2(float(x) - frac.x) * lanczos2(float(y) - frac.y);
            color += texture(u_InputColor, tapUV).rgb * w;
            totalWeight += w;
        }
    }

    return color * rcp(totalWeight);
}

// Compute 3x3 neighborhood AABB in YCoCg space
void computeNeighborhoodAABB(vec2 uv, out vec3 aabbMin, out vec3 aabbMax) {
    vec2 texelSize = 1.0 / u_OutputSize;
    aabbMin = vec3(1e10);
    aabbMax = vec3(-1e10);

    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 sampleUV = uv + vec2(x, y) * texelSize;
            vec3 ycocg = rgbToYCoCg(texture(u_InputColor, sampleUV).rgb);
            aabbMin = min(aabbMin, ycocg);
            aabbMax = max(aabbMax, ycocg);
        }
    }
}

// Clip history color to the AABB with rectification (FSR2 clip-to-box)
vec3 clipHistory(vec3 historyYCoCg, vec3 aabbMin, vec3 aabbMax) {
    vec3 center = (aabbMin + aabbMax) * 0.5;
    vec3 extents = (aabbMax - aabbMin) * 0.5 + FSR2_EPSILON;

    vec3 offset = historyYCoCg - center;
    vec3 unitOffset = offset / extents;
    float maxUnit = max(abs(unitOffset.x), max(abs(unitOffset.y), abs(unitOffset.z)));

    if (maxUnit > 1.0) {
        return center + offset / maxUnit;
    }
    return historyYCoCg;
}

// Find nearest depth in 3x3 neighborhood (closest-to-camera)
vec2 findNearestDepthUV(vec2 uv) {
    vec2 texelSize = 1.0 / u_InputSize;
    float nearestDepth = 1.0;
    vec2 nearestUV = uv;

    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 sampleUV = uv + vec2(x, y) * texelSize;
            float d = texture(u_InputDepth, sampleUV).r;
            if (d < nearestDepth) {
                nearestDepth = d;
                nearestUV = sampleUV;
            }
        }
    }
    return nearestUV;
}

// Compute accumulation weight based on velocity and disocclusion
float computeAccumulationWeight(vec2 uv, vec2 motionVector, float currentDepth) {
    float velocity = length(motionVector * u_OutputSize);

    // Disocclusion detection: check if reprojected depth matches
    vec2 prevUV = uv - motionVector;
    float disocclusion = 0.0;
    if (prevUV.x >= 0.0 && prevUV.x <= 1.0 && prevUV.y >= 0.0 && prevUV.y <= 1.0) {
        float prevDepth = texture(u_HistoryDepth, prevUV).r;
        float depthDiff = abs(currentDepth - prevDepth) / max(currentDepth, FSR2_EPSILON);
        disocclusion = smoothstep(0.01, 0.1, depthDiff);
    } else {
        disocclusion = 1.0;
    }

    // Higher velocity → less history trust; disocclusion → no history
    float velocityWeight = 1.0 - smoothstep(1.0, 16.0, velocity);
    float historyWeight = FSR2_HISTORY_WEIGHT * velocityWeight * (1.0 - disocclusion);

    return clamp(historyWeight, 0.0, FSR2_HISTORY_WEIGHT);
}

// Detect luminance instability (flickering)
float computeLumaInstability(vec2 uv, vec3 currentColor, vec3 historyColor) {
    float currentLuma = luminance(currentColor);
    float historyLuma = luminance(historyColor);

    float lumaDiff = abs(currentLuma - historyLuma) / max(currentLuma, FSR2_EPSILON);

    // Check neighborhood for consistency
    vec2 texelSize = 1.0 / u_OutputSize;
    float neighborLumaDiff = 0.0;
    int count = 0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            if (x == 0 && y == 0) continue;
            vec2 sampleUV = uv + vec2(x, y) * texelSize;
            float nLuma = luminance(texture(u_InputColor, sampleUV).rgb);
            neighborLumaDiff += abs(nLuma - currentLuma);
            count++;
        }
    }
    neighborLumaDiff /= float(count);

    // If temporal diff is much larger than spatial diff, it's instability
    float instability = smoothstep(FSR2_LUMA_INSTABILITY_THRESHOLD, 0.5,
                                    lumaDiff - neighborLumaDiff * 2.0);
    return instability;
}

void main() {
    vec2 uv = TexCoord;

    // Step 1: Lanczos2 upsample from low-res to display-res
    vec3 upsampled = lanczos2Upsample(uv);

    // Step 2: Get motion vector at nearest-depth pixel
    vec2 inputUV = uv * u_InputSize / u_OutputSize;
    vec2 nearestUV = findNearestDepthUV(inputUV);
    vec2 motionVector = texture(u_MotionVectors, nearestUV).xy;
    float currentDepth = texture(u_InputDepth, nearestUV).r;

    // Step 3: Compute neighborhood AABB in YCoCg
    vec3 aabbMin, aabbMax;
    computeNeighborhoodAABB(inputUV, aabbMin, aabbMax);

    // Step 4: Reproject and sample history
    vec2 prevUV = uv - motionVector;
    vec3 historyColor = vec3(0.0);
    bool historyValid = (prevUV.x >= 0.0 && prevUV.x <= 1.0 &&
                         prevUV.y >= 0.0 && prevUV.y <= 1.0);
    if (historyValid) {
        historyColor = texture(u_HistoryColor, prevUV).rgb;
    }

    // Step 5: Clip history to AABB
    vec3 historyYCoCg = rgbToYCoCg(historyColor);
    vec3 clippedHistory = yCoCgToRgb(clipHistory(historyYCoCg, aabbMin, aabbMax));

    // Step 6: Compute accumulation weight
    float accumWeight = historyValid ? computeAccumulationWeight(uv, motionVector, currentDepth) : 0.0;

    // Step 7: Detect luminance instability and reduce history weight
    float instability = computeLumaInstability(uv, upsampled, clippedHistory);
    accumWeight *= (1.0 - instability * 0.8);

    // Step 8: Final accumulation
    vec3 result = mix(upsampled, clippedHistory, accumWeight);

    // Clamp to valid range
    result = clamp(result, vec3(0.0), vec3(65504.0));

    FragColor = vec4(result, 1.0);
}
