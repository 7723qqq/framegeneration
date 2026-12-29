package com.framegeneration.fsr3;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.joml.Matrix4f;
import org.joml.Vector3f;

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
    private static volatile float currentMipBias = 0.0f;
    private static volatile FrameSnapshot currentFrameSnapshot;
    private static boolean historyResetRequested = true;
    private static boolean cameraHistoryInitialized = false;
    private static Object previousSceneIdentity;
    private static double previousCameraX;
    private static double previousCameraY;
    private static double previousCameraZ;

    private static final Object jitterLock = new Object();

    public record CameraParameters(float nearPlane, float farPlane, float verticalFovRadians, boolean valid) {
        private static CameraParameters invalid() {
            return new CameraParameters(0.0f, 0.0f, 0.0f, false);
        }
    }

    public record CameraTransform(Vector3f position, Vector3f up, Vector3f right, Vector3f forward) {}

    public record FrameSnapshot(
            int frameId,
            float jitterX,
            float jitterY,
            CameraParameters camera,
            CameraTransform transform,
            Matrix4f unjitteredProjection,
            boolean reset) {
        public boolean isValidFor(int expectedFrameId) {
            return frameId == expectedFrameId && camera != null && camera.valid()
                && transform != null && unjitteredProjection != null;
        }
    }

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
            currentFrameSnapshot = null;
            cameraHistoryInitialized = false;
            previousSceneIdentity = null;
            historyResetRequested = true;
            LOGGER.info("Camera jitter initialized: {}x{}", width, height);
        }
    }

    public void shutdown() {
        synchronized (jitterLock) {
            initialized = false;
            lastFrameId = -1;
            currentJitterX = 0.0f;
            currentJitterY = 0.0f;
            currentMipBias = 0.0f;
            currentFrameSnapshot = null;
            cameraHistoryInitialized = false;
            previousSceneIdentity = null;
            historyResetRequested = true;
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
        updateJitter(frameId, 0.5f);
    }

    public static void updateJitter(int frameId, float jitterScale) {
        synchronized (jitterLock) {
            if (frameId == lastFrameId) {
                return;
            }

            currentJitterX = calculateJitterX(frameId) * 2.0f * jitterScale;
            currentJitterY = calculateJitterY(frameId) * 2.0f * jitterScale;
            lastFrameId = frameId;
            currentFrameSnapshot = null;

            if (frameId % 60 == 0) {
                LOGGER.debug("Frame {} jitter = ({}, {})", frameId,
                    String.format("%.4f", currentJitterX), String.format("%.4f", currentJitterY));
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

        float[] result = new float[16];
        System.arraycopy(projectionMatrix, 0, result, 0, 16);
        if (renderWidth > 0 && renderHeight > 0) {
            result[8] += 2.0f * getJitterX() / renderWidth;
            result[9] -= 2.0f * getJitterY() / renderHeight;
        }
        return result;
    }

    public static Matrix4f applyJitterToProjection(Matrix4f projection, int width, int height) {
        float[] values = new float[16];
        projection.get(values);
        return new Matrix4f().set(applyJitterToProjection(values, width, height));
    }

    public static CameraParameters deriveCameraParameters(float[] projection) {
        if (projection == null || projection.length < 16 || projection[5] == 0.0f) {
            return CameraParameters.invalid();
        }

        float verticalFov = (float) (2.0 * Math.atan(1.0 / Math.abs(projection[5])));
        float a = projection[10];
        float b = projection[14];
        float near = 0.0f;
        float far = 0.0f;
        if (Math.abs(a - 1.0f) > 1e-6f && Math.abs(a + 1.0f) > 1e-6f) {
            near = b / (a - 1.0f);
            far = b / (a + 1.0f);
        } else if (Math.abs(a - 1.0f) <= 1e-6f && b > 0.0f) {
            near = b * 0.5f;
            far = Float.POSITIVE_INFINITY;
        }

        boolean valid = near > 0.0f && Float.isFinite(near)
            && (far > near || far == Float.POSITIVE_INFINITY)
            && verticalFov > 0.0f && verticalFov < (float) Math.PI;
        return valid ? new CameraParameters(near, far, verticalFov, true) : CameraParameters.invalid();
    }

    public static FrameSnapshot captureFrameSnapshot(
            int frameId, Matrix4f projection,
            double cameraX, double cameraY, double cameraZ,
            Vector3f cameraUp, Vector3f cameraRight, Vector3f cameraForward, Object sceneIdentity) {
        synchronized (jitterLock) {
            float[] projectionValues = new float[16];
            projection.get(projectionValues);
            CameraParameters camera = deriveCameraParameters(projectionValues);

            double dx = cameraX - previousCameraX;
            double dy = cameraY - previousCameraY;
            double dz = cameraZ - previousCameraZ;
            boolean sceneChanged = cameraHistoryInitialized && previousSceneIdentity != sceneIdentity;
            boolean cameraJump = cameraHistoryInitialized && dx * dx + dy * dy + dz * dz > 64.0 * 64.0;
            boolean reset = historyResetRequested || !cameraHistoryInitialized || sceneChanged || cameraJump;

            CameraTransform transform = new CameraTransform(
                new Vector3f((float) cameraX, (float) cameraY, (float) cameraZ),
                new Vector3f(cameraUp), new Vector3f(cameraRight), new Vector3f(cameraForward));
            currentFrameSnapshot = new FrameSnapshot(
                frameId, currentJitterX, currentJitterY, camera, transform, new Matrix4f(projection), reset);
            previousSceneIdentity = sceneIdentity;
            previousCameraX = cameraX;
            previousCameraY = cameraY;
            previousCameraZ = cameraZ;
            cameraHistoryInitialized = true;
            historyResetRequested = false;
            return currentFrameSnapshot;
        }
    }

    public static FrameSnapshot getCurrentFrameSnapshot() {
        return currentFrameSnapshot;
    }

    public static void requestHistoryReset() {
        synchronized (jitterLock) {
            historyResetRequested = true;
            cameraHistoryInitialized = false;
        }
    }

    public static float computeMipBias(int renderWidth, int displayWidth) {
        if (renderWidth <= 0 || displayWidth <= 0) {
            return 0.0f;
        }
        return (float) (Math.log((double) renderWidth / displayWidth) / Math.log(2.0));
    }

    public static void updateMipBias(int width, int displayWidth) {
        currentMipBias = computeMipBias(width, displayWidth);
    }

    public static float getCurrentMipBias() {
        return currentMipBias;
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
