package com.framegeneration.fsr3;

import org.slf4j.Logger;
import com.mojang.logging.LogUtils;

/**
 * @brief FSR3MatrixProvider - provider for framegeneration
 * @details Provides functionality for the FSR3MatrixProvider module.
 */
public class FSR3MatrixProvider {
    private static final Logger LOGGER = LogUtils.getLogger();

    private static float[] currentViewMatrix = new float[16];
    private static float[] currentProjectionMatrix = new float[16];
    private static float[] currentViewProjectionMatrix = new float[16];

    private static float[] previousViewMatrix = new float[16];
    private static float[] previousProjectionMatrix = new float[16];
    private static float[] previousViewProjectionMatrix = new float[16];

    private static boolean hasPreviousFrame = false;

    static {
        initializeIdentityMatrix(currentViewMatrix);
        initializeIdentityMatrix(currentProjectionMatrix);
        initializeIdentityMatrix(currentViewProjectionMatrix);
        initializeIdentityMatrix(previousViewMatrix);
        initializeIdentityMatrix(previousProjectionMatrix);
        initializeIdentityMatrix(previousViewProjectionMatrix);
    }

    private static void initializeIdentityMatrix(float[] matrix) {
        for (int i = 0; i < 16; i++) {
            matrix[i] = 0.0f;
        }
        matrix[0] = 1.0f;
        matrix[5] = 1.0f;
        matrix[10] = 1.0f;
        matrix[15] = 1.0f;
    }

    public static void updateMatrices(float[] viewMatrix, float[] projectionMatrix) {
        if (viewMatrix == null || projectionMatrix == null) {
            LOGGER.warn("[FSR3MatrixProvider] Null matrix passed to updateMatrices");
            return;
        }
        if (viewMatrix.length != 16 || projectionMatrix.length != 16) {
            LOGGER.warn("[FSR3MatrixProvider] Matrix length must be 16, got view={} proj={}",
                viewMatrix.length, projectionMatrix.length);
            return;
        }

        System.arraycopy(currentViewMatrix, 0, previousViewMatrix, 0, 16);
        System.arraycopy(currentProjectionMatrix, 0, previousProjectionMatrix, 0, 16);
        System.arraycopy(currentViewProjectionMatrix, 0, previousViewProjectionMatrix, 0, 16);

        System.arraycopy(viewMatrix, 0, currentViewMatrix, 0, 16);
        System.arraycopy(projectionMatrix, 0, currentProjectionMatrix, 0, 16);

        multiplyMatrices(currentViewMatrix, currentProjectionMatrix, currentViewProjectionMatrix);

        hasPreviousFrame = true;
    }

    private static void multiplyMatrices(float[] a, float[] b, float[] result) {
        if (a == null || b == null || result == null) return;
        int len = Math.min(a.length, Math.min(b.length, result.length));
        if (len < 16) {
            LOGGER.warn("[FSR3MatrixProvider] multiplyMatrices: array length {} < 16, skipping", len);
            return;
        }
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

    public static float[] getCurrentViewProjectionMatrix() {
        return currentViewProjectionMatrix.clone();
    }

    public static float[] getPreviousViewProjectionMatrix() {
        return previousViewProjectionMatrix.clone();
    }

    public static boolean hasPreviousFrame() {
        return hasPreviousFrame;
    }

    public static void resetHistory() {
        hasPreviousFrame = false;
        initializeIdentityMatrix(previousViewMatrix);
        initializeIdentityMatrix(previousProjectionMatrix);
        initializeIdentityMatrix(previousViewProjectionMatrix);
        LOGGER.debug("Matrix history reset");
    }

    public static float[] calculateMotionVectorScale(int renderWidth, int renderHeight) {
        return new float[] { (float) renderWidth, (float) renderHeight };
    }
}
