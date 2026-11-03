package com.framegeneration.fsr3;

import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3MatrixHistory component for framegeneration
 * @details Provides functionality for the FSR3MatrixHistory module.
 */
public class FSR3MatrixHistory {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/MatrixHistory");

    private static volatile FSR3MatrixHistory instance;
    private static final Object LOCK = new Object();

    private final Map<Integer, float[]> previousModelMatrices = new ConcurrentHashMap<>();
    private final Map<Integer, float[]> previousMVPs = new ConcurrentHashMap<>();

    private float[] previousViewMatrix = new float[16];
    private float[] previousProjectionMatrix = new float[16];
    private float[] previousViewProjectionMatrix = new float[16];

    private boolean hasPreviousMatrices = false;

    private final Object matrixLock = new Object();

    public static FSR3MatrixHistory getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3MatrixHistory();
                }
            }
        }
        return instance;
    }

    private FSR3MatrixHistory() {
        initializeIdentityMatrix(previousViewMatrix);
        initializeIdentityMatrix(previousProjectionMatrix);
        initializeIdentityMatrix(previousViewProjectionMatrix);
    }

    private void initializeIdentityMatrix(float[] matrix) {
        for (int i = 0; i < 16; i++) {
            matrix[i] = 0.0f;
        }
        matrix[0] = 1.0f;
        matrix[5] = 1.0f;
        matrix[10] = 1.0f;
        matrix[15] = 1.0f;
    }

    public void updateCameraMatrices(float[] viewMatrix, float[] projectionMatrix) {
        if (viewMatrix == null || viewMatrix.length != 16 || projectionMatrix == null || projectionMatrix.length != 16) {
            LOGGER.warn("[FSR3MatrixHistory] Invalid matrix passed to updateCameraMatrices");
            return;
        }
        synchronized (matrixLock) {
            if (hasPreviousMatrices) {
                multiplyMatrices(previousViewMatrix, previousProjectionMatrix, previousViewProjectionMatrix);
            }

            System.arraycopy(viewMatrix, 0, previousViewMatrix, 0, 16);
            System.arraycopy(projectionMatrix, 0, previousProjectionMatrix, 0, 16);

            hasPreviousMatrices = true;
        }
    }

    public void updateEntityMatrix(int entityId, float[] modelMatrix) {
        if (modelMatrix == null || modelMatrix.length != 16) {
            LOGGER.warn("[FSR3MatrixHistory] Invalid model matrix for entity {}", entityId);
            return;
        }
        synchronized (matrixLock) {
            float[] prevMatrix = new float[16];
            System.arraycopy(modelMatrix, 0, prevMatrix, 0, 16);
            previousModelMatrices.put(entityId, prevMatrix);
        }
    }

    public float[] getPreviousModelMatrix(int entityId) {
        synchronized (matrixLock) {
            float[] prev = previousModelMatrices.get(entityId);
            if (prev != null) {
                return prev.clone();
            }
            float[] identity = new float[16];
            initializeIdentityMatrix(identity);
            return identity;
        }
    }

    public float[] getPreviousMVP(int entityId) {
        synchronized (matrixLock) {
            float[] prev = previousMVPs.get(entityId);
            if (prev != null) {
                return prev.clone();
            }
            float[] identity = new float[16];
            initializeIdentityMatrix(identity);
            return identity;
        }
    }

    public float[] getPreviousViewProjectionMatrix() {
        synchronized (matrixLock) {
            return previousViewProjectionMatrix.clone();
        }
    }

    public void storeCurrentMVP(int entityId, float[] mvp) {
        if (mvp == null || mvp.length != 16) {
            LOGGER.warn("[FSR3MatrixHistory] Invalid MVP matrix for entity {}", entityId);
            return;
        }
        synchronized (matrixLock) {
            float[] stored = new float[16];
            System.arraycopy(mvp, 0, stored, 0, 16);
            previousMVPs.put(entityId, stored);
        }
    }

    public void calculateMotionVector(
            float[] currentMVP, float[] previousMVP,
            float currentX, float currentY, float currentZ, float currentW,
            float[] motionVector) {

        float currentNDCX = currentX / currentW;
        float currentNDCY = currentY / currentW;

        float prevX = previousMVP[0] * currentX + previousMVP[4] * currentY +
                      previousMVP[8] * currentZ + previousMVP[12] * currentW;
        float prevY = previousMVP[1] * currentX + previousMVP[5] * currentY +
                      previousMVP[9] * currentZ + previousMVP[13] * currentW;
        float prevW = previousMVP[3] * currentX + previousMVP[7] * currentY +
                      previousMVP[11] * currentZ + previousMVP[15] * currentW;

        if (Math.abs(prevW) < 0.0001f) {
            prevW = 0.0001f;
        }

        float prevNDCX = prevX / prevW;
        float prevNDCY = prevY / prevW;

        motionVector[0] = (currentNDCX - prevNDCX) * 0.5f;
        motionVector[1] = (currentNDCY - prevNDCY) * 0.5f;
    }

    public void calculateScreenSpaceMotionVector(
            float[] currentMVP, float[] previousMVP,
            float worldX, float worldY, float worldZ,
            int screenWidth, int screenHeight,
            float[] motionVector) {

        float currentX = currentMVP[0] * worldX + currentMVP[4] * worldY +
                         currentMVP[8] * worldZ + currentMVP[12];
        float currentY = currentMVP[1] * worldX + currentMVP[5] * worldY +
                         currentMVP[9] * worldZ + currentMVP[13];
        float currentZ = currentMVP[2] * worldX + currentMVP[6] * worldY +
                         currentMVP[10] * worldZ + currentMVP[14];
        float currentW = currentMVP[3] * worldX + currentMVP[7] * worldY +
                         currentMVP[11] * worldZ + currentMVP[15];

        float prevX = previousMVP[0] * worldX + previousMVP[4] * worldY +
                      previousMVP[8] * worldZ + previousMVP[12];
        float prevY = previousMVP[1] * worldX + previousMVP[5] * worldY +
                      previousMVP[9] * worldZ + previousMVP[13];
        float prevW = previousMVP[3] * worldX + previousMVP[7] * worldY +
                      previousMVP[11] * worldZ + previousMVP[15];

        if (Math.abs(currentW) < 0.0001f) currentW = 0.0001f;
        if (Math.abs(prevW) < 0.0001f) prevW = 0.0001f;

        float currentScreenX = (currentX / currentW + 1.0f) * 0.5f * screenWidth;
        float currentScreenY = (1.0f - (currentY / currentW + 1.0f) * 0.5f) * screenHeight;

        float prevScreenX = (prevX / prevW + 1.0f) * 0.5f * screenWidth;
        float prevScreenY = (1.0f - (prevY / prevW + 1.0f) * 0.5f) * screenHeight;

        motionVector[0] = currentScreenX - prevScreenX;
        motionVector[1] = currentScreenY - prevScreenY;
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

    public void clear() {
        synchronized (matrixLock) {
            previousModelMatrices.clear();
            previousMVPs.clear();
            hasPreviousMatrices = false;
        }
    }

    public void cleanup() {
        clear();
    }
}
