package com.framegeneration.render;

import org.slf4j.Logger;
import com.mojang.logging.LogUtils;

/**
 * @brief FSRMotionVectorGenerator component for framegeneration
 * @details Provides functionality for the FSRMotionVectorGenerator module.
 */
public class FSRMotionVectorGenerator {
    private static final Logger LOGGER = LogUtils.getLogger();

    private int width;
    private int height;
    private volatile boolean initialized = false;

    private float[] currentViewProj = new float[16];
    private float[] previousViewProj = new float[16];
    private volatile boolean hasPreviousFrame = false;

    public FSRMotionVectorGenerator() {
        initializeIdentityMatrix(currentViewProj);
        initializeIdentityMatrix(previousViewProj);
    }

    private void initializeIdentityMatrix(float[] matrix) {
        for (int i = 0; i < 16; i++) matrix[i] = 0.0f;
        matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1.0f;
    }

    public void initialize(int width, int height) {
        if (width <= 0 || height <= 0) {
            LOGGER.error("Invalid dimensions for motion vector generator: {}x{}", width, height);
            return;
        }

        this.width = width;
        this.height = height;
        this.initialized = true;
        this.hasPreviousFrame = false;
        LOGGER.info("Motion vector generator initialized: {}x{}", width, height);
    }

    public void updateMatrices(float[] viewMatrix, float[] projectionMatrix) {
        System.arraycopy(currentViewProj, 0, previousViewProj, 0, 16);

        multiplyMatrices(viewMatrix, projectionMatrix, currentViewProj);

        hasPreviousFrame = true;
    }

    private void multiplyMatrices(float[] a, float[] b, float[] result) {
        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 4; col++) {
                float sum = 0.0f;
                for (int k = 0; k < 4; k++) {
                    sum += a[row * 4 + k] * b[k * 4 + col];
                }
                result[row * 4 + col] = sum;
            }
        }
    }

    public float[] generateMotionVectors(int depthTexture) {
        if (!initialized || !hasPreviousFrame) {
            LOGGER.debug("Motion vector generator not ready: initialized={}, hasPreviousFrame={}", initialized, hasPreviousFrame);
            return new float[width * height * 2];
        }

        float[] motionVectors = new float[width * height * 2];

        float[] invCurrentVP = invertMatrix(currentViewProj);
        if (invCurrentVP == null) {
            LOGGER.warn("Failed to invert current view-projection matrix");
            return motionVectors;
        }

        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int idx = (y * width + x) * 2;

                float ndcX = (2.0f * x / width - 1.0f);
                float ndcY = (1.0f - 2.0f * y / height);

                float[] currentPos = {ndcX, ndcY, 0.5f, 1.0f};
                float[] worldPos = multiplyMatrixVector(invCurrentVP, currentPos);

                if (worldPos[3] < 0.0001f) {
                    motionVectors[idx] = 0.0f;
                    motionVectors[idx + 1] = 0.0f;
                    continue;
                }

                worldPos[0] /= worldPos[3];
                worldPos[1] /= worldPos[3];
                worldPos[2] /= worldPos[3];
                worldPos[3] = 1.0f;

                float[] prevPos = multiplyMatrixVector(previousViewProj, worldPos);

                if (Math.abs(prevPos[3]) < 0.0001f) {
                    motionVectors[idx] = 0.0f;
                    motionVectors[idx + 1] = 0.0f;
                    continue;
                }

                float prevNdcX = prevPos[0] / prevPos[3];
                float prevNdcY = prevPos[1] / prevPos[3];

                float motionX = (ndcX - prevNdcX) * width * 0.5f;
                float motionY = (ndcY - prevNdcY) * height * 0.5f;

                motionVectors[idx] = motionX;
                motionVectors[idx + 1] = motionY;
            }
        }

        LOGGER.debug("Generated motion vectors for {}x{} resolution", width, height);
        return motionVectors;
    }

    private float[] invertMatrix(float[] matrix) {
        float[] inv = new float[16];

        float det = matrix[0] * (matrix[5] * matrix[10] * matrix[15] - matrix[5] * matrix[11] * matrix[14] - matrix[9] * matrix[6] * matrix[15] + matrix[9] * matrix[7] * matrix[14] + matrix[13] * matrix[6] * matrix[11] - matrix[13] * matrix[7] * matrix[10])
                  - matrix[1] * (matrix[4] * matrix[10] * matrix[15] - matrix[4] * matrix[11] * matrix[14] - matrix[8] * matrix[6] * matrix[15] + matrix[8] * matrix[7] * matrix[14] + matrix[12] * matrix[6] * matrix[11] - matrix[12] * matrix[7] * matrix[10])
                  + matrix[2] * (matrix[4] * matrix[9] * matrix[15] - matrix[4] * matrix[11] * matrix[13] - matrix[8] * matrix[5] * matrix[15] + matrix[8] * matrix[7] * matrix[13] + matrix[12] * matrix[5] * matrix[11] - matrix[12] * matrix[7] * matrix[9])
                  - matrix[3] * (matrix[4] * matrix[9] * matrix[14] - matrix[4] * matrix[10] * matrix[13] - matrix[8] * matrix[5] * matrix[14] + matrix[8] * matrix[6] * matrix[13] + matrix[12] * matrix[5] * matrix[10] - matrix[12] * matrix[6] * matrix[9]);

        if (Math.abs(det) < 0.0000001f) {
            LOGGER.warn("Matrix is singular (determinant is near zero: {}), returning identity matrix as fallback", det);
            initializeIdentityMatrix(inv);
            return inv;
        }

        float invDet = 1.0f / det;

        inv[0] = (matrix[5] * matrix[10] * matrix[15] - matrix[5] * matrix[11] * matrix[14] - matrix[9] * matrix[6] * matrix[15] + matrix[9] * matrix[7] * matrix[14] + matrix[13] * matrix[6] * matrix[11] - matrix[13] * matrix[7] * matrix[10]) * invDet;
        inv[1] = -(matrix[1] * matrix[10] * matrix[15] - matrix[1] * matrix[11] * matrix[14] - matrix[9] * matrix[2] * matrix[15] + matrix[9] * matrix[3] * matrix[14] + matrix[13] * matrix[2] * matrix[11] - matrix[13] * matrix[3] * matrix[10]) * invDet;
        inv[2] = (matrix[1] * matrix[6] * matrix[15] - matrix[1] * matrix[7] * matrix[14] - matrix[5] * matrix[2] * matrix[15] + matrix[5] * matrix[3] * matrix[14] + matrix[13] * matrix[2] * matrix[7] - matrix[13] * matrix[3] * matrix[6]) * invDet;
        inv[3] = -(matrix[1] * matrix[6] * matrix[11] - matrix[1] * matrix[7] * matrix[10] - matrix[5] * matrix[2] * matrix[11] + matrix[5] * matrix[3] * matrix[10] + matrix[9] * matrix[2] * matrix[7] - matrix[9] * matrix[3] * matrix[6]) * invDet;

        inv[4] = -(matrix[4] * matrix[10] * matrix[15] - matrix[4] * matrix[11] * matrix[14] - matrix[8] * matrix[6] * matrix[15] + matrix[8] * matrix[7] * matrix[14] + matrix[12] * matrix[6] * matrix[11] - matrix[12] * matrix[7] * matrix[10]) * invDet;
        inv[5] = (matrix[0] * matrix[10] * matrix[15] - matrix[0] * matrix[11] * matrix[14] - matrix[8] * matrix[2] * matrix[15] + matrix[8] * matrix[3] * matrix[14] + matrix[12] * matrix[2] * matrix[11] - matrix[12] * matrix[3] * matrix[10]) * invDet;
        inv[6] = -(matrix[0] * matrix[6] * matrix[15] - matrix[0] * matrix[7] * matrix[14] - matrix[4] * matrix[2] * matrix[15] + matrix[4] * matrix[3] * matrix[14] + matrix[12] * matrix[2] * matrix[7] - matrix[12] * matrix[3] * matrix[6]) * invDet;
        inv[7] = (matrix[0] * matrix[6] * matrix[11] - matrix[0] * matrix[7] * matrix[10] - matrix[4] * matrix[2] * matrix[11] + matrix[4] * matrix[3] * matrix[10] + matrix[8] * matrix[2] * matrix[7] - matrix[8] * matrix[3] * matrix[6]) * invDet;

        inv[8] = (matrix[4] * matrix[9] * matrix[15] - matrix[4] * matrix[11] * matrix[13] - matrix[8] * matrix[5] * matrix[15] + matrix[8] * matrix[7] * matrix[13] + matrix[12] * matrix[5] * matrix[11] - matrix[12] * matrix[7] * matrix[9]) * invDet;
        inv[9] = -(matrix[0] * matrix[9] * matrix[15] - matrix[0] * matrix[11] * matrix[13] - matrix[8] * matrix[1] * matrix[15] + matrix[8] * matrix[3] * matrix[13] + matrix[12] * matrix[1] * matrix[11] - matrix[12] * matrix[3] * matrix[9]) * invDet;
        inv[10] = (matrix[0] * matrix[5] * matrix[15] - matrix[0] * matrix[7] * matrix[13] - matrix[4] * matrix[1] * matrix[15] + matrix[4] * matrix[3] * matrix[13] + matrix[12] * matrix[1] * matrix[7] - matrix[12] * matrix[3] * matrix[5]) * invDet;
        inv[11] = -(matrix[0] * matrix[5] * matrix[11] - matrix[0] * matrix[7] * matrix[9] - matrix[4] * matrix[1] * matrix[11] + matrix[4] * matrix[3] * matrix[9] + matrix[8] * matrix[1] * matrix[7] - matrix[8] * matrix[3] * matrix[5]) * invDet;

        inv[12] = -(matrix[4] * matrix[9] * matrix[14] - matrix[4] * matrix[10] * matrix[13] - matrix[8] * matrix[5] * matrix[14] + matrix[8] * matrix[6] * matrix[13] + matrix[12] * matrix[5] * matrix[10] - matrix[12] * matrix[6] * matrix[9]) * invDet;
        inv[13] = (matrix[0] * matrix[9] * matrix[14] - matrix[0] * matrix[10] * matrix[13] - matrix[8] * matrix[1] * matrix[14] + matrix[8] * matrix[2] * matrix[13] + matrix[12] * matrix[1] * matrix[10] - matrix[12] * matrix[2] * matrix[9]) * invDet;
        inv[14] = -(matrix[0] * matrix[5] * matrix[14] - matrix[0] * matrix[6] * matrix[13] - matrix[4] * matrix[1] * matrix[14] + matrix[4] * matrix[2] * matrix[13] + matrix[12] * matrix[1] * matrix[6] - matrix[12] * matrix[2] * matrix[5]) * invDet;
        inv[15] = (matrix[0] * matrix[5] * matrix[10] - matrix[0] * matrix[6] * matrix[9] - matrix[4] * matrix[1] * matrix[10] + matrix[4] * matrix[2] * matrix[9] + matrix[8] * matrix[1] * matrix[6] - matrix[8] * matrix[2] * matrix[5]) * invDet;

        return inv;
    }

    private float[] multiplyMatrixVector(float[] matrix, float[] vector) {
        float[] result = new float[4];
        for (int i = 0; i < 4; i++) {
            result[i] = 0.0f;
            for (int j = 0; j < 4; j++) {
                result[i] += matrix[i * 4 + j] * vector[j];
            }
        }
        return result;
    }

    public void reset() {
        hasPreviousFrame = false;
        initializeIdentityMatrix(previousViewProj);
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean hasPreviousFrame() {
        return hasPreviousFrame;
    }

    public java.nio.FloatBuffer getMotionVectorData() {
        if (!initialized) {
            LOGGER.warn("Motion vector generator not initialized, returning empty buffer");
            return createEmptyMotionVectorBuffer(1, 1);
        }

        int pixelCount = width * height;
        java.nio.FloatBuffer motionBuffer = java.nio.ByteBuffer
            .allocateDirect(pixelCount * 2 * 4)
            .order(java.nio.ByteOrder.nativeOrder())
            .asFloatBuffer();

        if (!hasPreviousFrame) {
            for (int i = 0; i < pixelCount * 2; i++) {
                motionBuffer.put(0.0f);
            }
            motionBuffer.rewind();
            LOGGER.debug("No previous frame, returning zero motion vectors");
            return motionBuffer;
        }

        float[] invCurrentVP = invertMatrix(currentViewProj);
        if (invCurrentVP == null) {
            LOGGER.warn("Failed to invert current view-projection matrix, returning zero vectors");
            for (int i = 0; i < pixelCount * 2; i++) {
                motionBuffer.put(0.0f);
            }
            motionBuffer.rewind();
            return motionBuffer;
        }

        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                float u = (float) x / width;
                float v = (float) y / height;

                float ndcX = u * 2.0f - 1.0f;
                float ndcY = v * 2.0f - 1.0f;

                float[] worldPos = multiplyMatrixVector(invCurrentVP, new float[]{ndcX, ndcY, 0.5f, 1.0f});

                if (Math.abs(worldPos[3]) < 0.0001f) {
                    motionBuffer.put(0.0f);
                    motionBuffer.put(0.0f);
                    continue;
                }

                worldPos[0] /= worldPos[3];
                worldPos[1] /= worldPos[3];
                worldPos[2] /= worldPos[3];
                worldPos[3] = 1.0f;

                float[] prevPos = multiplyMatrixVector(previousViewProj, worldPos);

                if (Math.abs(prevPos[3]) < 0.0001f) {
                    motionBuffer.put(0.0f);
                    motionBuffer.put(0.0f);
                    continue;
                }

                float prevNdcX = prevPos[0] / prevPos[3];
                float prevNdcY = prevPos[1] / prevPos[3];

                float motionX = (ndcX - prevNdcX) * width * 0.5f;
                float motionY = (ndcY - prevNdcY) * height * 0.5f;

                motionBuffer.put(motionX);
                motionBuffer.put(motionY);
            }
        }

        motionBuffer.rewind();
        LOGGER.debug("Generated motion vectors for {}x{} resolution", width, height);
        return motionBuffer;
    }

    private java.nio.FloatBuffer createEmptyMotionVectorBuffer(int w, int h) {
        int pixelCount = w * h;
        java.nio.FloatBuffer buffer = java.nio.ByteBuffer
            .allocateDirect(pixelCount * 2 * 4)
            .order(java.nio.ByteOrder.nativeOrder())
            .asFloatBuffer();
        for (int i = 0; i < pixelCount * 2; i++) {
            buffer.put(0.0f);
        }
        buffer.rewind();
        return buffer;
    }
}
