package com.framegeneration.fsr3;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;

import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3CameraJitter component for framegeneration
 * @details Provides functionality for the FSR3CameraJitter module.
 */
public class FSR3CameraJitter {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/CameraJitter");

    private static volatile FSR3CameraJitter instance;
    private static final Object LOCK = new Object();

    private static final int HALTON_BASE_X = 2;
    private static final int HALTON_BASE_Y = 3;

    private static final int DEFAULT_RENDER_WIDTH = FSR3Constants.DEFAULT_RENDER_WIDTH;
    private static final int DEFAULT_RENDER_HEIGHT = FSR3Constants.DEFAULT_RENDER_HEIGHT;

    private static float currentJitterX = 0.0f;
    private static float currentJitterY = 0.0f;

    private static int renderWidth = DEFAULT_RENDER_WIDTH;
    private static int renderHeight = DEFAULT_RENDER_HEIGHT;

    private static boolean initialized = false;
    private static int lastFrameId = -1;

    private static final Object jitterLock = new Object();

    public static FSR3CameraJitter getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3CameraJitter();
                }
            }
        }
        return instance;
    }

    public void initialize(int width, int height) {
        synchronized (jitterLock) {
            renderWidth = width;
            renderHeight = height;
            initialized = true;
            lastFrameId = -1;
            currentJitterX = 0.0f;
            currentJitterY = 0.0f;
            LOGGER.info("Camera jitter initialized: {}x{}", width, height);
        }
    }

    public void shutdown() {
        synchronized (jitterLock) {
            initialized = false;
            lastFrameId = -1;
            currentJitterX = 0.0f;
            currentJitterY = 0.0f;
            LOGGER.info("Camera jitter shutdown");
        }
    }

    public int getRenderWidth() { return renderWidth; }
    public int getRenderHeight() { return renderHeight; }

    public float getCurrentJitterX() {
        return getJitterX();
    }

    public float getCurrentJitterY() {
        return getJitterY();
    }

    public boolean isInitialized() {
        synchronized (jitterLock) {
            return initialized && renderWidth > 0 && renderHeight > 0;
        }
    }

    public int getLastFrameId() {
        synchronized (jitterLock) {
            return lastFrameId;
        }
    }

    public static float halton(int index, int base) {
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

    public static float calculateJitterX(int frameId) {
        float haltonValue = halton(frameId, HALTON_BASE_X);
        return haltonValue - 0.5f;
    }

    public static float calculateJitterY(int frameId) {
        float haltonValue = halton(frameId, HALTON_BASE_Y);
        return haltonValue - 0.5f;
    }

    public static void updateJitter(int frameId) {
        synchronized (jitterLock) {
            if (frameId == lastFrameId) {
                return;
            }

            currentJitterX = calculateJitterX(frameId);
            currentJitterY = calculateJitterY(frameId);
            lastFrameId = frameId;

            if (frameId % 60 == 0) {
                LOGGER.debug(" {}:  = ({}, {})", frameId, String.format("%.4f", currentJitterX), String.format("%.4f", currentJitterY));
            }
        }
    }

    public static float getJitterX() {
        synchronized (jitterLock) {
            return currentJitterX;
        }
    }

    public static float getJitterY() {
        synchronized (jitterLock) {
            return currentJitterY;
        }
    }

    public static float getJitterX(int frameId) {
        return calculateJitterX(frameId);
    }

    public static float getJitterY(int frameId) {
        return calculateJitterY(frameId);
    }

    public static float[] applyJitterToProjection(
        float[] projectionMatrix,
        int renderWidth,
        int renderHeight
    ) {
        if (projectionMatrix == null || projectionMatrix.length < 16) {
            LOGGER.warn("Invalid projection matrix provided");
            return new float[16];
        }

        float jitterX = getJitterX();
        float jitterY = getJitterY();

        float jitterOffsetX = (renderWidth > 0) ? (jitterX / renderWidth) : 0.0f;
        float jitterOffsetY = (renderHeight > 0) ? (jitterY / renderHeight) : 0.0f;

        float[] result = new float[16];
        System.arraycopy(projectionMatrix, 0, result, 0, 16);

        float scaleX = 2.0f;
        float scaleY = 2.0f;

        if (result[0] != 0.0f && result[5] != 0.0f && result[10] != 1.0f) {
            float near = 1.0f / result[10];
            float far = 1.0f / result[14];

            if (far < near) {
                float temp = near;
                near = far;
                far = temp;
            }

            float depthRange = far - near;
            if (depthRange > 0.0f) {
                scaleX = (far - near) / far;
            }
        }

        result[8] += jitterOffsetX * scaleX;
        result[9] += jitterOffsetY * scaleY;

        float jitterMagnitude = (float)Math.sqrt(jitterOffsetX * jitterOffsetX + jitterOffsetY * jitterOffsetY);
        if (jitterMagnitude > 0.01f) {
            float fovRad = (float)Math.atan(1.0f / result[0]);
            float fovDeg = fovRad * 180.0f / (float)Math.PI;

            if (fovDeg > 30.0f && fovDeg < 120.0f) {
                float fovScale = (float)Math.tan(fovRad * 0.5f);
                result[8] *= 1.0f + jitterMagnitude * fovScale * 0.1f;
                result[9] *= 1.0f + jitterMagnitude * fovScale * 0.1f;
            }
        }

        return result;
    }

    private static float[] multiplyMatrices(float[] a, float[] b) {
        float[] result = new float[16];

        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 4; col++) {
                float sum = 0.0f;
                for (int k = 0; k < 4; k++) {
                    sum += a[row * 4 + k] * b[k * 4 + col];
                }
                result[row * 4 + col] = sum;
            }
        }

        return result;
    }

    public static void printDebugInfo(int frameId) {
        LOGGER.info("FSR3 Camera Jitter Debug Info:");
        LOGGER.info("    Frame ID: {}", frameId);
        LOGGER.info("   Halton X: {}", String.format("%.6f", halton(frameId, HALTON_BASE_X)));
        LOGGER.info("   Halton Y: {}", String.format("%.6f", halton(frameId, HALTON_BASE_Y)));
        LOGGER.info("    Jitter X: {}", String.format("%.6f", getJitterX(frameId)));
        LOGGER.info("    Jitter Y: {}", String.format("%.6f", getJitterY(frameId)));
    }
}
