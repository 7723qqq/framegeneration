package com.framegeneration.render;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import org.joml.Matrix4f;
import org.slf4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.mojang.logging.LogUtils;

/**
 * @brief FSRTemporalAccumulator component for framegeneration
 * @details Provides functionality for the FSRTemporalAccumulator module.
 */
public class FSRTemporalAccumulator {
    private static final Logger LOGGER = LogUtils.getLogger();

    private int width;
    private int height;
    private int displayWidth;
    private int displayHeight;
    private volatile boolean initialized = false;

    private FloatBuffer historyColorBuffer;
    private FloatBuffer historyDepthBuffer;
    private IntBuffer historyLockBuffer;

    private int frameCount = 0;
    private float[] jitterOffset = new float[2];
    private float[] prevJitterOffset = new float[2];

    private Matrix4f prevViewProjectionMatrix = new Matrix4f();
    private Matrix4f invPrevViewProjectionMatrix = new Matrix4f();
    private boolean hasHistory = false;

    private static final float LOCK_THRESHOLD = 0.85f;
    private static final float LOCK_TRUST = 0.95f;
    private static final float TEMPORAL_BLEND_MIN = 0.04f;
    private static final float TEMPORAL_BLEND_MAX = 0.20f;

    private float[] luminanceHistory;
    private float[] varianceBuffer;

    private int[] lockStatusBuffer;
    private float[] lockTrustBuffer;

    private FloatBuffer motionVectorBuffer;
    private FloatBuffer depthBuffer;
    private FloatBuffer currentColorBuffer;

    private float nearPlane = 0.05f;
    private float farPlane = FSR3Constants.DEFAULT_FAR_PLANE;
    private boolean depthInverted = false;

    public void initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
            LOGGER.error("Invalid dimensions: render={}x{}, display={}x{}",
                        renderWidth, renderHeight, displayWidth, displayHeight);
            return;
        }

        this.width = renderWidth;
        this.height = renderHeight;
        this.displayWidth = displayWidth;
        this.displayHeight = displayHeight;

        int pixelCount = renderWidth * renderHeight;

        historyColorBuffer = ByteBuffer.allocateDirect(pixelCount * 4 * 4).asFloatBuffer();
        historyDepthBuffer = ByteBuffer.allocateDirect(pixelCount * 4).asFloatBuffer();
        historyLockBuffer = ByteBuffer.allocateDirect(pixelCount * 4).asIntBuffer();

        luminanceHistory = new float[pixelCount];
        varianceBuffer = new float[pixelCount];
        lockStatusBuffer = new int[pixelCount];
        lockTrustBuffer = new float[pixelCount];

        for (int i = 0; i < pixelCount; i++) {
            lockTrustBuffer[i] = 1.0f;
        }

        motionVectorBuffer = ByteBuffer.allocateDirect(pixelCount * 2 * 4).asFloatBuffer();
        depthBuffer = ByteBuffer.allocateDirect(pixelCount * 4).asFloatBuffer();
        currentColorBuffer = ByteBuffer.allocateDirect(pixelCount * 4 * 4).asFloatBuffer();

        initialized = true;
        hasHistory = false;
        frameCount = 0;

        LOGGER.info("FSR Temporal Accumulator initialized: render={}x{}, display={}x{}",
                    renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public void setJitterOffset(float jitterX, float jitterY) {
        prevJitterOffset[0] = jitterOffset[0];
        prevJitterOffset[1] = jitterOffset[1];
        jitterOffset[0] = jitterX;
        jitterOffset[1] = jitterY;
    }

    public void setViewProjectionMatrix(Matrix4f viewProjection) {
        prevViewProjectionMatrix.set(invPrevViewProjectionMatrix);
        if (viewProjection != null) {
            viewProjection.invert(invPrevViewProjectionMatrix);
        }
    }

    public void setDepthConfiguration(boolean inverted, float near, float far) {
        this.depthInverted = inverted;
        this.nearPlane = near;
        this.farPlane = far;
    }

    public FloatBuffer accumulate(FloatBuffer currentColor, FloatBuffer depth,
                                   FloatBuffer motionVectors, FloatBuffer reactiveMask) {
        if (!initialized) {
            return currentColor;
        }

        int pixelCount = width * height;
        int expectedInputSize = pixelCount * 4;

        if (currentColor == null || currentColor.remaining() < expectedInputSize) {
            LOGGER.warn("accumulate: Input buffer size mismatch. Expected: {}, Got: {}",
                expectedInputSize, currentColor != null ? currentColor.remaining() : 0);
            return null;
        }

        FloatBuffer result = ByteBuffer.allocateDirect(pixelCount * 4 * 4).asFloatBuffer();

        if (!hasHistory) {
            for (int i = 0; i < pixelCount; i++) {
                int idx = i * 4;
                historyColorBuffer.put(idx, currentColor.get(idx));
                historyColorBuffer.put(idx + 1, currentColor.get(idx + 1));
                historyColorBuffer.put(idx + 2, currentColor.get(idx + 2));
                historyColorBuffer.put(idx + 3, currentColor.get(idx + 3));

                if (depth != null) {
                    historyDepthBuffer.put(i, depth.get(i));
                }

                result.put(idx, currentColor.get(idx));
                result.put(idx + 1, currentColor.get(idx + 1));
                result.put(idx + 2, currentColor.get(idx + 2));
                result.put(idx + 3, currentColor.get(idx + 3));
            }
            hasHistory = true;
            frameCount++;
            result.rewind();
            return result;
        }

        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int pixelIndex = y * width + x;
                int colorIdx = pixelIndex * 4;
                int motionIdx = pixelIndex * 2;

                float currentR = currentColor.get(colorIdx);
                float currentG = currentColor.get(colorIdx + 1);
                float currentB = currentColor.get(colorIdx + 2);
                float currentA = currentColor.get(colorIdx + 3);

                float motionX = motionVectors != null ? motionVectors.get(motionIdx) : 0.0f;
                float motionY = motionVectors != null ? motionVectors.get(motionIdx + 1) : 0.0f;

                float prevX = x + motionX * width + jitterOffset[0] - prevJitterOffset[0];
                float prevY = y + motionY * height + jitterOffset[1] - prevJitterOffset[1];

                float reactive = reactiveMask != null ? reactiveMask.get(pixelIndex) : 0.0f;

                float currentDepth = depth != null ? depth.get(pixelIndex) : 1.0f;

                float finalR, finalG, finalB, finalA;

                if (prevX >= 0 && prevX < width - 1 && prevY >= 0 && prevY < height - 1) {
                    int prevX0 = (int) prevX;
                    int prevY0 = (int) prevY;
                    int prevX1 = prevX0 + 1;
                    int prevY1 = prevY0 + 1;

                    float fx = prevX - prevX0;
                    float fy = prevY - prevY0;

                    int idx00 = (prevY0 * width + prevX0) * 4;
                    int idx10 = (prevY0 * width + prevX1) * 4;
                    int idx01 = (prevY1 * width + prevX0) * 4;
                    int idx11 = (prevY1 * width + prevX1) * 4;

                    float histR = bilinearInterpolate(
                        historyColorBuffer.get(idx00), historyColorBuffer.get(idx10),
                        historyColorBuffer.get(idx01), historyColorBuffer.get(idx11),
                        fx, fy
                    );
                    float histG = bilinearInterpolate(
                        historyColorBuffer.get(idx00 + 1), historyColorBuffer.get(idx10 + 1),
                        historyColorBuffer.get(idx01 + 1), historyColorBuffer.get(idx11 + 1),
                        fx, fy
                    );
                    float histB = bilinearInterpolate(
                        historyColorBuffer.get(idx00 + 2), historyColorBuffer.get(idx10 + 2),
                        historyColorBuffer.get(idx01 + 2), historyColorBuffer.get(idx11 + 2),
                        fx, fy
                    );
                    float histA = bilinearInterpolate(
                        historyColorBuffer.get(idx00 + 3), historyColorBuffer.get(idx10 + 3),
                        historyColorBuffer.get(idx01 + 3), historyColorBuffer.get(idx11 + 3),
                        fx, fy
                    );

                    float prevDepth = bilinearInterpolate(
                        historyDepthBuffer.get(prevY0 * width + prevX0),
                        historyDepthBuffer.get(prevY0 * width + prevX1),
                        historyDepthBuffer.get(prevY1 * width + prevX0),
                        historyDepthBuffer.get(prevY1 * width + prevX1),
                        fx, fy
                    );

                    boolean disoccluded = isDisoccluded(currentDepth, prevDepth, motionX, motionY);

                    float[] currentLuminance = computeLuminance(currentR, currentG, currentB);
                    float[] histLuminance = computeLuminance(histR, histG, histB);

                    float[] clampedHist = clampHistoryColor(
                        histR, histG, histB,
                        currentColor, x, y
                    );
                    histR = clampedHist[0];
                    histG = clampedHist[1];
                    histB = clampedHist[2];

                    float blendFactor = computeTemporalBlend(
                        currentLuminance[0], histLuminance[0],
                        reactive, disoccluded,
                        lockTrustBuffer[pixelIndex]
                    );

                    if (disoccluded || reactive > 0.5f) {
                        blendFactor = TEMPORAL_BLEND_MIN;
                        lockTrustBuffer[pixelIndex] = 0.0f;
                    }

                    finalR = currentR * (1.0f - blendFactor) + histR * blendFactor;
                    finalG = currentG * (1.0f - blendFactor) + histG * blendFactor;
                    finalB = currentB * (1.0f - blendFactor) + histB * blendFactor;
                    finalA = currentA * (1.0f - blendFactor) + histA * blendFactor;

                    updateLockStatus(pixelIndex, currentLuminance[0], histLuminance[0]);

                } else {
                    finalR = currentR;
                    finalG = currentG;
                    finalB = currentB;
                    finalA = currentA;

                    lockTrustBuffer[pixelIndex] = 0.0f;
                }

                result.put(colorIdx, finalR);
                result.put(colorIdx + 1, finalG);
                result.put(colorIdx + 2, finalB);
                result.put(colorIdx + 3, finalA);

                historyColorBuffer.put(colorIdx, finalR);
                historyColorBuffer.put(colorIdx + 1, finalG);
                historyColorBuffer.put(colorIdx + 2, finalB);
                historyColorBuffer.put(colorIdx + 3, finalA);

                if (depth != null) {
                    historyDepthBuffer.put(pixelIndex, currentDepth);
                }
            }
        }

        frameCount++;
        result.rewind();
        return result;
    }

    private float bilinearInterpolate(float v00, float v10, float v01, float v11, float fx, float fy) {
        float top = v00 * (1.0f - fx) + v10 * fx;
        float bottom = v01 * (1.0f - fx) + v11 * fx;
        return top * (1.0f - fy) + bottom * fy;
    }

    private boolean isDisoccluded(float currentDepth, float prevDepth, float motionX, float motionY) {
        float depthThreshold = 0.01f;

        if (depthInverted) {
            return Math.abs(currentDepth - prevDepth) > depthThreshold && currentDepth < prevDepth;
        } else {
            return Math.abs(currentDepth - prevDepth) > depthThreshold && currentDepth > prevDepth;
        }
    }

    private float[] computeLuminance(float r, float g, float b) {
        float luminance = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        return new float[] { luminance };
    }

    private float[] clampHistoryColor(float histR, float histG, float histB,
                                       FloatBuffer currentColor, int centerX, int centerY) {
        float minR = Float.MAX_VALUE, minG = Float.MAX_VALUE, minB = Float.MAX_VALUE;
        float maxR = Float.MIN_VALUE, maxG = Float.MIN_VALUE, maxB = Float.MIN_VALUE;

        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int nx = centerX + dx;
                int ny = centerY + dy;

                if (nx >= 0 && nx < width && ny >= 0 && ny < height) {
                    int idx = (ny * width + nx) * 4;
                    float r = currentColor.get(idx);
                    float g = currentColor.get(idx + 1);
                    float b = currentColor.get(idx + 2);

                    minR = Math.min(minR, r);
                    minG = Math.min(minG, g);
                    minB = Math.min(minB, b);

                    maxR = Math.max(maxR, r);
                    maxG = Math.max(maxG, g);
                    maxB = Math.max(maxB, b);
                }
            }
        }

        float expansion = 0.25f;
        minR -= expansion;
        minG -= expansion;
        minB -= expansion;
        maxR += expansion;
        maxG += expansion;
        maxB += expansion;

        return new float[] {
            clamp(histR, minR, maxR),
            clamp(histG, minG, maxG),
            clamp(histB, minB, maxB)
        };
    }

    private float clamp(float value, float min, float max) {
        return Math.max(min, Math.min(max, value));
    }

    private float computeTemporalBlend(float currentLum, float histLum,
                                        float reactive, boolean disoccluded, float lockTrust) {
        float baseBlend = TEMPORAL_BLEND_MAX;

        if (disoccluded) {
            return TEMPORAL_BLEND_MIN;
        }

        float lumDiff = Math.abs(currentLum - histLum);
        float lumBlend = Math.min(1.0f, lumDiff * 2.0f);

        float motionBlend = reactive;

        float trustBlend = 1.0f - lockTrust;

        float finalBlend = baseBlend * (1.0f - lumBlend) * (1.0f - motionBlend) * (1.0f - trustBlend);

        return clamp(finalBlend, TEMPORAL_BLEND_MIN, TEMPORAL_BLEND_MAX);
    }

    private void updateLockStatus(int pixelIndex, float currentLum, float histLum) {
        float lumDiff = Math.abs(currentLum - histLum);

        if (lumDiff < 0.01f) {
            lockStatusBuffer[pixelIndex]++;
            lockTrustBuffer[pixelIndex] = Math.min(1.0f, lockTrustBuffer[pixelIndex] + 0.1f);
        } else {
            lockStatusBuffer[pixelIndex] = 0;
            lockTrustBuffer[pixelIndex] = Math.max(0.0f, lockTrustBuffer[pixelIndex] - 0.2f);
        }
    }

    public void reset() {
        if (historyColorBuffer != null) {
            historyColorBuffer.clear();
        }
        if (historyDepthBuffer != null) {
            historyDepthBuffer.clear();
        }
        if (historyLockBuffer != null) {
            historyLockBuffer.clear();
        }

        if (luminanceHistory != null) {
            for (int i = 0; i < luminanceHistory.length; i++) {
                luminanceHistory[i] = 0.0f;
            }
        }

        if (varianceBuffer != null) {
            for (int i = 0; i < varianceBuffer.length; i++) {
                varianceBuffer[i] = 0.0f;
            }
        }

        if (lockStatusBuffer != null) {
            for (int i = 0; i < lockStatusBuffer.length; i++) {
                lockStatusBuffer[i] = 0;
            }
        }

        if (lockTrustBuffer != null) {
            for (int i = 0; i < lockTrustBuffer.length; i++) {
                lockTrustBuffer[i] = 1.0f;
            }
        }

        hasHistory = false;
        frameCount = 0;

        LOGGER.debug("Temporal accumulator reset");
    }

    public void resize(int newWidth, int newHeight) {
        if (this.width != newWidth || this.height != newHeight) {
            reset();
            initialize(newWidth, newHeight, displayWidth, displayHeight);
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean hasHistory() {
        return hasHistory;
    }

    public int getFrameCount() {
        return frameCount;
    }

    public int getWidth() {
        return width;
    }

    public int getHeight() {
        return height;
    }

    public float[] getJitterOffset() {
        return jitterOffset.clone();
    }

    public FloatBuffer getHistoryColorBuffer() {
        return historyColorBuffer;
    }

    public FloatBuffer getHistoryDepthBuffer() {
        return historyDepthBuffer;
    }

    public void cleanup() {
        historyColorBuffer = null;
        historyDepthBuffer = null;
        historyLockBuffer = null;
        luminanceHistory = null;
        varianceBuffer = null;
        lockStatusBuffer = null;
        lockTrustBuffer = null;
        motionVectorBuffer = null;
        depthBuffer = null;
        currentColorBuffer = null;
        initialized = false;
        hasHistory = false;

        LOGGER.info("Temporal accumulator cleaned up");
    }

    public void setHaltonJitter(int frameIndex, int sampleCount) {
        if (width <= 0 || height <= 0) {
            return;
        }

        float jitterX = halton(frameIndex % sampleCount + 1, 2) - 0.5f;
        float jitterY = halton(frameIndex % sampleCount + 1, 3) - 0.5f;

        jitterX *= 2.0f / width;
        jitterY *= 2.0f / height;

        setJitterOffset(jitterX, jitterY);
    }

    private float halton(int index, int base) {
        float result = 0.0f;
        float f = 1.0f / base;
        int i = index;

        while (i > 0) {
            result += f * (i % base);
            i = (int) Math.floor(i / (float) base);
            f = f / base;
        }

        return result;
    }

    public float[] computeVariance(FloatBuffer currentColor, int x, int y) {
        float sumR = 0, sumG = 0, sumB = 0;
        float sumR2 = 0, sumG2 = 0, sumB2 = 0;
        int count = 0;

        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int nx = x + dx;
                int ny = y + dy;

                if (nx >= 0 && nx < width && ny >= 0 && ny < height) {
                    int idx = (ny * width + nx) * 4;
                    float r = currentColor.get(idx);
                    float g = currentColor.get(idx + 1);
                    float b = currentColor.get(idx + 2);

                    sumR += r; sumG += g; sumB += b;
                    sumR2 += r * r; sumG2 += g * g; sumB2 += b * b;
                    count++;
                }
            }
        }

        float meanR = sumR / count, meanG = sumG / count, meanB = sumB / count;
        float varR = sumR2 / count - meanR * meanR;
        float varG = sumG2 / count - meanG * meanG;
        float varB = sumB2 / count - meanB * meanB;

        return new float[] { varR, varG, varB };
    }
}
