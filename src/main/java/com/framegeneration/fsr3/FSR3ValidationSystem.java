package com.framegeneration.fsr3;

import java.util.ArrayList;
import java.util.List;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.depth.FSR3DepthBuffer;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMask;

/**
 * @brief FSR3ValidationSystem component for framegeneration
 * @details Provides functionality for the FSR3ValidationSystem module.
 */
public class FSR3ValidationSystem {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Validation");

    private static volatile FSR3ValidationSystem instance;
    private static final Object LOCK = new Object();

    public static class ValidationResult {
        public final String name;
        public final boolean passed;
        public final String message;
        public final long timestamp;

        public ValidationResult(String name, boolean passed, String message) {
            this.name = name;
            this.passed = passed;
            this.message = message;
            this.timestamp = System.currentTimeMillis();
        }

        @Override
        public String toString() {
            return (passed ? "✅" : "❌") + " " + name + ": " + message;
        }
    }

    private final List<ValidationResult> results = new ArrayList<>();

    private volatile boolean validated = false;
    private int passCount = 0;
    private int failCount = 0;

    private float baselineFPS = 0.0f;
    private float fsr3FPS = 0.0f;
    private int fpsSampleCount = 0;

    public static FSR3ValidationSystem getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ValidationSystem();
                }
            }
        }
        return instance;
    }

    private FSR3ValidationSystem() {
        LOGGER.info("FSR3 ValidationSystem initialized");
    }

    public boolean validateAll() {
        LOGGER.info("[SEARCH] Starting FSR3 validation...");

        results.clear();
        passCount = 0;
        failCount = 0;

        validateVulkanInitialization();
        validateFSR3Context();
        validateDepthBuffer();
        validateMotionVectors();
        validateReactiveMask();
        validateCameraJitter();
        validateUISeparation();
        validateRenderPipeline();
        validateShaderManager();
        validateTextureIntegrity();
        validateMemoryUsage();

        validated = true;

        LOGGER.info("[LIST] Results: {} passed / {} failed", passCount, failCount);

        for (ValidationResult result : results) {
            LOGGER.info("  {}", result);
        }

        return failCount == 0;
    }

    private void validateVulkanInitialization() {
        try {
            boolean nativeInit = FSR3Native.isInitialized();

            if (nativeInit) {
                addResult("Vulkan", true, "Initialized");
            } else {
                addResult("Vulkan", false, "Not initialized");
            }
        } catch (Exception e) {
            addResult("Vulkan", false, "Error: " + e.getMessage());
        }
    }

    private void validateFSR3Context() {
        try {
            FSR3Manager manager = FSR3Manager.getInstance();

            if (manager.isInitialized()) {
                addResult("FSR3", true, "Initialized");
            } else {
                addResult("FSR3", false, "Not initialized");
            }
        } catch (Exception e) {
            addResult("FSR3", false, "Error: " + e.getMessage());
        }
    }

    private void validateDepthBuffer() {
        try {
            FSR3DepthBuffer depthBuffer = FSR3DepthBuffer.getInstance();

            if (!depthBuffer.isInitialized()) {
                addResult("DepthBuffer", false, "Not initialized");
                return;
            }

            int depthTex = depthBuffer.getDepthTexture();
            int linearDepthTex = depthBuffer.getLinearDepthTexture();

            if (depthTex == 0 || !GL11.glIsTexture(depthTex)) {
                addResult("DepthBuffer", false, "Invalid texture");
                return;
            }

            if (linearDepthTex == 0 || !GL11.glIsTexture(linearDepthTex)) {
                addResult("DepthBuffer", false, "Invalid linear depth texture");
                return;
            }

            String config = String.format("inverted=%b, infinite=%b, near=%.2f, far=%.2f",
                depthBuffer.isDepthInverted(),
                depthBuffer.isDepthInfinite(),
                depthBuffer.getNearPlane(),
                depthBuffer.getFarPlane());

            addResult("DepthBuffer", true, "Config: " + config);

        } catch (Exception e) {
            addResult("DepthBuffer", false, "Error: " + e.getMessage());
        }
    }

    private void validateMotionVectors() {
        try {
            FSR3MotionVectors motionVectors = FSR3MotionVectors.getInstance();

            if (!motionVectors.isInitialized()) {
                addResult("MotionVectors", false, "Not initialized");
                return;
            }

            int motionTex = motionVectors.getMotionVectorTexture();

            if (motionTex == 0 || !GL11.glIsTexture(motionTex)) {
                addResult("MotionVectors", false, "Invalid motion vector texture");
                return;
            }

            if (!motionVectors.hasValidData()) {
                addResult("MotionVectors", false, "No valid motion vector data");
                return;
            }

            addResult("MotionVectors", true,
                String.format("Active, Frame ID: %d", motionVectors.getFrameId()));

        } catch (Exception e) {
            addResult("MotionVectors", false, "Error: " + e.getMessage());
        }
    }

    private void validateReactiveMask() {
        try {
            FSR3ReactiveMask reactiveMask = FSR3ReactiveMask.getInstance();

            if (!reactiveMask.isInitialized()) {
                addResult("ReactiveMask", false, "Not initialized");
                return;
            }

            int maskTex = reactiveMask.getReactiveMaskTexture();

            if (maskTex == 0 || !GL11.glIsTexture(maskTex)) {
                addResult("ReactiveMask", false, "Invalid reactive mask texture");
                return;
            }

            addResult("ReactiveMask", true, "Valid");

        } catch (Exception e) {
            addResult("ReactiveMask", false, "Error: " + e.getMessage());
        }
    }

    private void validateCameraJitter() {
        try {
            FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();

            if (!jitter.isInitialized()) {
                addResult("CameraJitter", false, "Not initialized");
                return;
            }

            float jitterX = jitter.getCurrentJitterX();
            float jitterY = jitter.getCurrentJitterY();

            if (jitterX == 0.0f && jitterY == 0.0f) {
                addResult("CameraJitter", true, "Zero jitter (no movement)");
            } else {
                addResult("CameraJitter", true,
                    String.format("Active: (%.4f, %.4f)", jitterX, jitterY));
            }

        } catch (Exception e) {
            addResult("CameraJitter", false, "Error: " + e.getMessage());
        }
    }

    private void validateUISeparation() {
        try {
            FSR3UISeparation uiSep = FSR3UISeparation.getInstance();

            if (!uiSep.isInitialized()) {
                addResult("UI", false, "UI separation not initialized");
                return;
            }

            addResult("UI", true, "UI separation active");

        } catch (Exception e) {
            addResult("UI", false, "Error: " + e.getMessage());
        }
    }

    private void validateRenderPipeline() {
        try {
            FSR3RenderPipeline pipeline = FSR3RenderPipeline.getInstance();

            if (!pipeline.isInitialized()) {
                addResult("RenderPipeline", false, "Not initialized");
                return;
            }

            long colorTex = pipeline.getColorTexture();
            long outputTex = pipeline.getOutputTexture();

            if (colorTex == 0 || !GL11.glIsTexture((int)colorTex)) {
                addResult("RenderPipeline", false, "Invalid color texture");
                return;
            }

            if (outputTex == 0 || !GL11.glIsTexture((int)outputTex)) {
                addResult("RenderPipeline", false, "Invalid output texture");
                return;
            }

            addResult("RenderPipeline", true,
                String.format("Active, Frame ID: %d", pipeline.getFrameId()));

        } catch (Exception e) {
            addResult("RenderPipeline", false, "Error: " + e.getMessage());
        }
    }

    private void validateShaderManager() {
        try {
            FSR3ShaderManager shaderManager = FSR3ShaderManager.getInstance();

            if (!shaderManager.isInitialized()) {
                addResult("ShaderManager", false, "Not initialized");
                return;
            }

            int shaderCount = shaderManager.getShaderCount();

            addResult("ShaderManager", true,
                String.format("Loaded %d shaders", shaderCount));

        } catch (Exception e) {
            addResult("ShaderManager", false, "Error: " + e.getMessage());
        }
    }

    private void validateTextureIntegrity() {
        try {
            int[] maxTextureSize = new int[1];
            GL11.glGetIntegerv(GL11.GL_MAX_TEXTURE_SIZE, maxTextureSize);

            if (maxTextureSize[0] > 0) {
                addResult("TextureIntegrity", true, "Max texture size: " + maxTextureSize[0]);
            } else {
                addResult("TextureIntegrity", false, "Invalid max texture size");
            }

        } catch (Exception e) {
            addResult("TextureIntegrity", false, "Error: " + e.getMessage());
        }
    }

    private void validateMemoryUsage() {
        try {
            Runtime runtime = Runtime.getRuntime();
            long usedMemory = (runtime.totalMemory() - runtime.freeMemory()) / 1024 / 1024;
            long maxMemory = runtime.maxMemory() / 1024 / 1024;

            if (usedMemory > maxMemory * 0.9) {
                addResult("MemoryUsage", false,
                    String.format("CRITICAL: %dMB / %dMB", usedMemory, maxMemory));
            } else {
                addResult("MemoryUsage", true,
                    String.format("Normal: %dMB / %dMB", usedMemory, maxMemory));
            }

        } catch (Exception e) {
            addResult("MemoryUsage", false, "Error: " + e.getMessage());
        }
    }

    private void addResult(String name, boolean passed, String message) {
        ValidationResult result = new ValidationResult(name, passed, message);
        results.add(result);

        if (passed) {
            passCount++;
        } else {
            failCount++;
        }
    }

    public void recordFPSSample(float fps, boolean withFSR3) {
        if (withFSR3) {
            fsr3FPS += fps;
        } else {
            baselineFPS += fps;
        }
        fpsSampleCount++;
    }

    public ValidationResult validateFPSImprovement() {
        if (fpsSampleCount < 60) {
            return new ValidationResult("FPSImprovement", false, "Insufficient samples (need 60)");
        }

        float avgBaseline = baselineFPS / (fpsSampleCount / 2);
        float avgFSR3 = fsr3FPS / (fpsSampleCount / 2);

        if (avgFSR3 <= avgBaseline) {
            return new ValidationResult("FPSImprovement", false,
                String.format("No improvement: FSR3 %.1f vs Baseline %.1f", avgBaseline, avgFSR3));
        }

        float improvement = (avgFSR3 - avgBaseline) / avgBaseline * 100;

        return new ValidationResult("FPSImprovement", true,
            String.format("Improved: %.1f%% (%.1f -> %.1f)", improvement, avgBaseline, avgFSR3));
    }

    public List<ValidationResult> getResults() {
        return new ArrayList<>(results);
    }

    public int getPassCount() {
        return passCount;
    }

    public int getFailCount() {
        return failCount;
    }

    public boolean isValidated() {
        return validated;
    }

    public void reset() {
        results.clear();
        validated = false;
        passCount = 0;
        failCount = 0;
        baselineFPS = 0;
        fsr3FPS = 0;
        fpsSampleCount = 0;
    }

    public void printReport() {
        LOGGER.info("╔════════════════════════════════════════════╗");
        LOGGER.info("║           FSR3 Validation Report         ║");
        LOGGER.info("╠════════════════════════════════════════════╣");

        for (ValidationResult result : results) {
            String status = result.passed ? "✅ PASS" : "❌ FAIL";
            LOGGER.info("║ {} - {}", status, result.name);
            LOGGER.info("║    {}", result.message);
        }

        LOGGER.info("╠════════════════════════════════════════════╣");
        LOGGER.info("║ Summary: {} passed / {} failed", passCount, failCount);
        LOGGER.info("╚════════════════════════════════════════════╝");
    }
}
