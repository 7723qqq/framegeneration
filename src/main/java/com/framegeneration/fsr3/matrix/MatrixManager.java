package com.framegeneration.fsr3.matrix;

import java.nio.FloatBuffer;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief MatrixManager - manager for framegeneration
 * @details Provides functionality for the MatrixManager module.
 */
public class MatrixManager {
    private static volatile float[] currentViewMatrix = new float[16];
    private static volatile float[] currentProjectionMatrix = new float[16];
    private static volatile float[] previousViewMatrix = new float[16];
    private static volatile float[] previousProjectionMatrix = new float[16];

    public static void setCurrentViewMatrix(FloatBuffer viewMatrix) {
        if (viewMatrix == null || viewMatrix.remaining() < 16) {
            FSR3Logger.warn("[MatrixManager] Invalid view matrix buffer");
            return;
        }

        try {
            float[] viewArray = new float[16];
            viewMatrix.rewind();
            viewMatrix.get(viewArray);
            FSR3Native.setMVPMatrices(viewArray, null);
            System.arraycopy(viewArray, 0, currentViewMatrix, 0, 16);
        } catch (Exception e) {
            FSR3Logger.error("[MatrixManager] Failed to set current view matrix", e);
        }
    }

    public static void setCurrentProjectionMatrix(FloatBuffer projMatrix) {
        if (projMatrix == null || projMatrix.remaining() < 16) {
            FSR3Logger.warn("[MatrixManager] Invalid projection matrix buffer");
            return;
        }

        try {
            float[] projArray = new float[16];
            projMatrix.rewind();
            projMatrix.get(projArray);
            FSR3Native.setMVPMatrices(null, projArray);
            System.arraycopy(projArray, 0, currentProjectionMatrix, 0, 16);
        } catch (Exception e) {
            FSR3Logger.error("[MatrixManager] Failed to set current projection matrix", e);
        }
    }

    public static void setPreviousViewMatrix(FloatBuffer viewMatrix) {
        if (viewMatrix == null || viewMatrix.remaining() < 16) {
            FSR3Logger.warn("[MatrixManager] Invalid previous view matrix buffer");
            return;
        }

        try {
            float[] prevViewArray = new float[16];
            viewMatrix.rewind();
            viewMatrix.get(prevViewArray);
            FSR3Native.setPreviousMVPMatrices(prevViewArray, null);
            System.arraycopy(prevViewArray, 0, previousViewMatrix, 0, 16);
        } catch (Exception e) {
            FSR3Logger.error("[MatrixManager] Failed to set previous view matrix", e);
        }
    }

    public static void setPreviousProjectionMatrix(FloatBuffer projMatrix) {
        if (projMatrix == null || projMatrix.remaining() < 16) {
            FSR3Logger.warn("[MatrixManager] Invalid previous projection matrix buffer");
            return;
        }

        try {
            float[] prevProjArray = new float[16];
            projMatrix.rewind();
            projMatrix.get(prevProjArray);
            FSR3Native.setPreviousMVPMatrices(null, prevProjArray);
            System.arraycopy(prevProjArray, 0, previousProjectionMatrix, 0, 16);
        } catch (Exception e) {
            FSR3Logger.error("[MatrixManager] Failed to set previous projection matrix", e);
        }
    }

    public static float[] getCurrentViewMatrix() {
        return currentViewMatrix.clone();
    }

    public static float[] getCurrentProjectionMatrix() {
        return currentProjectionMatrix.clone();
    }

    public static float[] getPreviousViewMatrix() {
        return previousViewMatrix.clone();
    }

    public static float[] getPreviousProjectionMatrix() {
        return previousProjectionMatrix.clone();
    }

    public static float[] getCurrentViewMatrixCached() {
        return currentViewMatrix.clone();
    }

    public static float[] getCurrentProjectionMatrixCached() {
        return currentProjectionMatrix.clone();
    }

    public static float[] getPreviousViewMatrixCached() {
        return previousViewMatrix.clone();
    }

    public static float[] getPreviousProjectionMatrixCached() {
        return previousProjectionMatrix.clone();
    }
}
