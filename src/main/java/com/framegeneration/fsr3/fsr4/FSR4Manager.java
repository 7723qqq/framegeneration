package com.framegeneration.fsr3.fsr4;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.FSRHardwareManager;
import com.framegeneration.fsr3.FSR3VulkanUtils;
import com.mojang.logging.LogUtils;
import org.lwjgl.system.MemoryUtil;
import org.slf4j.Logger;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.ShortBuffer;

public class FSR4Manager {
    private static final Logger LOGGER = LogUtils.getLogger();
    private static volatile FSR4Manager instance;
    private static final Object LOCK = new Object();

    public static FSR4Manager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR4Manager();
                }
            }
        }
        return instance;
    }

    private volatile boolean initialized = false;
    private int srcWidth = 0;
    private int srcHeight = 0;
    private int dstWidth = 0;
    private int dstHeight = 0;

    private FSR4Mode currentMode = FSR4Mode.DISABLED;
    private FSR4Mode bestAvailableMode = FSR4Mode.DISABLED;
    private String fallbackReason = "";

    private long vkDevice = 0;
    private long vkPhysicalDevice = 0;
    private long vkQueue = 0;
    private long vkCommandPool = 0;
    private long vkPipelineLayout = 0;
    private long vkPipeline = 0;
    private long vkDescriptorPool = 0;

    private ShortBuffer conv1WeightsBuffer;
    private ShortBuffer conv2WeightsBuffer;
    private ShortBuffer conv3WeightsBuffer;

    private ByteBuffer configUniformBuffer;

    private FSR4Config config = new FSR4Config();

    protected FSR4Manager() {
    }

    public enum FSR4Mode {
        DISABLED(0, "Disabled"),
        OFFICIAL_SDK(1, "Official SDK (FP8)"),
        LIGHTWEIGHT_CNN(2, "Lightweight CNN"),
        BILINEAR(3, "Bilinear Fallback");

        private final int id;
        private final String name;

        FSR4Mode(int id, String name) {
            this.id = id;
            this.name = name;
        }

        public int getId() {
            return id;
        }

        public String getName() {
            return name;
        }
    }

    public static class FSR4Config {
        public boolean useOfficialSDK = true;
        public boolean enableEdgeEnhancement = true;
        public boolean enableColorCorrection = true;
        public boolean enableDetailBoost = true;
        public float sharpness = 0.5f;
        public float denoiseStrength = 0.3f;
        public float detailBoost = 0.2f;
        public float aiConfidence = 0.8f;
        public int qualityMode = 1;

        public void updateFromFSR3Config() {
            this.sharpness = FSR3Config.getSharpness();
            this.qualityMode = FSR3Config.getQualityMode().ordinal();
        }
    }

    public boolean initialize(int srcWidth, int srcHeight, 
                              int dstWidth, int dstHeight) {
        if (initialized) {
            LOGGER.warn("[FSR4] FSR4Manager ");
            return true;
        }

        LOGGER.info("[FSR4]  FSR4 ...");
        LOGGER.info("[FSR4] ：{}x{} -> {}x{}", srcWidth, srcHeight, dstWidth, dstHeight);

        this.srcWidth = srcWidth;
        this.srcHeight = srcHeight;
        this.dstWidth = dstWidth;
        this.dstHeight = dstHeight;

        if (!detectHardwareCapabilities()) {
            LOGGER.warn("[FSR4] ，");
        }

        selectBestAvailableMode();

        if (!initializeSelectedMode()) {
            LOGGER.error("[FSR4] ");
            return false;
        }

        loadLightweightCNNWeights();

        createConfigUniformBuffer();

        initialized = true;

        LOGGER.info("[FSR4] FSR4 ");
        LOGGER.info("[FSR4] ：{}", currentMode.getName());
        LOGGER.info("[FSR4] ：{}", bestAvailableMode.getName());
        LOGGER.info("[FSR4] ：{}", fallbackReason);

        return true;
    }

    private boolean detectHardwareCapabilities() {
        LOGGER.info("[FSR4] ...");

        boolean supportsFP8 = detectFP8Support();
        LOGGER.info("[FSR4] FP8 ：{}", supportsFP8);

        boolean supportsTensorCore = detectTensorCoreSupport();
        LOGGER.info("[FSR4] Tensor Core ：{}", supportsTensorCore);

        boolean supportsRequiredExtensions = checkVulkanExtensions();
        LOGGER.info("[FSR4] Vulkan ：{}", supportsRequiredExtensions);

        boolean sdkAvailable = FSR3Native.FSR4Facade.isAvailable();
        LOGGER.info("[FSR4] FSR4 SDK ：{}", sdkAvailable);

        config.useOfficialSDK = supportsFP8 && supportsTensorCore && sdkAvailable;

        return true;
    }

    private boolean detectFP8Support() {
        if (FSR3Native.BackendFacade.isInitialized()) {
            try {
                boolean hasFloat16Int8 = FSR3Native.checkDeviceExtensionSupport("VK_KHR_shader_float16_int8");
                if (hasFloat16Int8) {
                    LOGGER.debug("FP8Vulkan");
                    return true;
                }
            } catch (Exception e) {
                LOGGER.warn("Vulkan APIFP8，GPU", e);
            }
        }

        String gpuName = FSRHardwareManager.getGPUName();
        if (gpuName == null) {
            return false;
        }

        String lower = gpuName.toLowerCase();

        if (lower.contains("rtx 40") || lower.contains("rtx 4000") ||
            lower.contains("rtx 50") || lower.contains("rtx 6000")) {
            return true;
        }

        if (lower.contains("rx 8") || lower.contains("rx 8000")) {
            return true;
        }

        if (lower.contains("arc b")) {
            return true;
        }

        return false;
    }

    private boolean detectTensorCoreSupport() {
        if (FSR3Native.BackendFacade.isInitialized()) {
            try {
                boolean hasComputeDerivatives = FSR3Native.checkDeviceExtensionSupport("VK_KHR_compute_shader_derivatives");
                boolean hasFloat16Int8 = FSR3Native.checkDeviceExtensionSupport("VK_KHR_shader_float16_int8");
                if (hasComputeDerivatives && hasFloat16Int8) {
                    LOGGER.debug("Tensor Core/Vulkan");
                    return true;
                }
            } catch (Exception e) {
                LOGGER.warn("Vulkan APITensor Core，GPU", e);
            }
        }

        String gpuName = FSRHardwareManager.getGPUName();
        if (gpuName == null) {
            return false;
        }

        String lower = gpuName.toLowerCase();

        if (lower.contains("nvidia") || lower.contains("rtx")) {
            return lower.contains("rtx 20") || lower.contains("rtx 30") || 
                   lower.contains("rtx 40") || lower.contains("rtx 50");
        }

        if (lower.contains("amd") || lower.contains("radeon")) {
            return lower.contains("rx 7") || lower.contains("rx 8");
        }

        if (lower.contains("intel") || lower.contains("arc")) {
            return lower.contains("arc") || lower.contains("iris xe");
        }

        return false;
    }

    private boolean checkVulkanExtensions() {
        return FSR3VulkanUtils.checkExtensionSupport("VK_KHR_shader_float16_int8");
    }

    private void selectBestAvailableMode() {
        if (config.useOfficialSDK && FSR3Native.FSR4Facade.isAvailable()) {
            bestAvailableMode = FSR4Mode.OFFICIAL_SDK;
            currentMode = FSR4Mode.OFFICIAL_SDK;
            fallbackReason = " - ";
            LOGGER.info("[FSR4]  SDK ");
        } else if (hasComputeShaderSupport()) {
            bestAvailableMode = FSR4Mode.LIGHTWEIGHT_CNN;
            currentMode = FSR4Mode.LIGHTWEIGHT_CNN;
            fallbackReason = " FP8， CNN";
            LOGGER.info("[FSR4]  CNN ");
        } else {
            bestAvailableMode = FSR4Mode.BILINEAR;
            currentMode = FSR4Mode.BILINEAR;
            fallbackReason = "，";
            LOGGER.info("[FSR4] ");
        }
    }

    private boolean initializeSelectedMode() {
        switch (currentMode) {
            case OFFICIAL_SDK:
                return initializeOfficialSDK();
            case LIGHTWEIGHT_CNN:
                return initializeLightweightCNN();
            case BILINEAR:
                return true;
            default:
                return false;
        }
    }

    private boolean initializeOfficialSDK() {
        LOGGER.info("[FSR4]  SDK ...");

        try {
            boolean result = FSR3Native.nativeInitializeOfficialFrameGeneration(
                vkDevice,
                vkPhysicalDevice,
                vkQueue,
                0,
                srcWidth,
                srcHeight,
                dstWidth,
                dstHeight,
                false,
                FSR3Config.isDepthInverted(),
                false,
                FSR3Config.isDebugEnabled()
            );

            if (!result) {
                LOGGER.error("[FSR4]  SDK ");
                currentMode = FSR4Mode.LIGHTWEIGHT_CNN;
                fallbackReason = " SDK ， CNN";
                return initializeLightweightCNN();
            }

            LOGGER.info("[FSR4]  SDK ");
            return true;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("[FSR4] nativeInitializeOfficialFrameGeneration not found", e);
            currentMode = FSR4Mode.LIGHTWEIGHT_CNN;
            fallbackReason = "Native library not loaded";
            return initializeLightweightCNN();
        } catch (NullPointerException e) {
            LOGGER.error("[FSR4] nativeInitializeOfficialFrameGeneration NPE", e);
            currentMode = FSR4Mode.LIGHTWEIGHT_CNN;
            fallbackReason = "Null pointer in native call";
            return initializeLightweightCNN();
        } catch (Exception e) {
            LOGGER.error("[FSR4] nativeInitializeOfficialFrameGeneration failed", e);
            currentMode = FSR4Mode.LIGHTWEIGHT_CNN;
            fallbackReason = "SDK init exception";
            return initializeLightweightCNN();
        }
    }

    private boolean initializeLightweightCNN() {
        LOGGER.info("[FSR4]  CNN ...");

        if (!createLightweightCNNPipeline()) {
            LOGGER.error("[FSR4]  CNN ");
            return false;
        }

        LOGGER.info("[FSR4]  CNN ");
        return true;
    }

    private boolean createLightweightCNNPipeline() {
        LOGGER.info("[FSR4]  CNN : {}x{} -> {}x{}", 
            srcWidth, srcHeight, dstWidth, dstHeight);

        if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
            LOGGER.error("[FSR4] ");
            return false;
        }

        long pipelineHandle = FSR3Native.createLightweightNNPipeline(
            srcWidth, srcHeight,
            dstWidth, dstHeight
        );

        if (pipelineHandle == 0) {
            LOGGER.error("[FSR4]  NN ");
            return false;
        }

        this.vkPipeline = pipelineHandle;

        LOGGER.info("[FSR4]  CNN : handle=0x{}", Long.toHexString(pipelineHandle));
        return true;
    }

    private void loadLightweightCNNWeights() {
        LOGGER.info("[FSR4]  CNN ...");

        conv1WeightsBuffer = MemoryUtil.memAllocShort(432);

        conv2WeightsBuffer = MemoryUtil.memAllocShort(1152);

        conv3WeightsBuffer = MemoryUtil.memAllocShort(216);

        fillDefaultWeights();

        LOGGER.info("[FSR4] CNN ");
    }

    private void fillDefaultWeights() {
        conv1WeightsBuffer.clear();
        conv2WeightsBuffer.clear();
        conv3WeightsBuffer.clear();

        fillConv1Weights();
        fillConv2Weights();
        fillConv3Weights();

        conv1WeightsBuffer.flip();
        conv2WeightsBuffer.flip();
        conv3WeightsBuffer.flip();
    }

    private void fillConv1Weights() {
        float[][][] kernels = {
            {{0, -1, 0}, {-1, 4, -1}, {0, -1, 0}},
            {{-1, -1, -1}, {-1, 8, -1}, {-1, -1, -1}},
            {{1, 2, 1}, {0, 0, 0}, {-1, -2, -1}},
            {{1, 0, -1}, {2, 0, -2}, {1, 0, -1}},
            {{0, 0, 0}, {0, 1, 0}, {0, 0, 0}},
            {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
            {{-1, 0, 1}, {-2, 0, 2}, {-1, 0, 1}},
            {{-1, -2, -1}, {0, 0, 0}, {1, 2, 1}},
            {{0, 1, 0}, {1, -4, 1}, {0, 1, 0}},
            {{1, -2, 1}, {-2, 4, -2}, {1, -2, 1}},
            {{-1, -1, 0}, {-1, 0, 1}, {0, 1, 1}},
            {{0, -1, -1}, {1, 0, -1}, {1, 1, 0}},
            {{1, 1, 0}, {1, 0, -1}, {0, -1, -1}},
            {{0, 1, 1}, {-1, 0, 1}, {-1, -1, 0}},
            {{2, 0, 0}, {0, -1, 0}, {0, 0, -1}},
            {{0, 0, 2}, {0, -1, 0}, {-1, 0, 0}}
        };

        for (int k = 0; k < 16; k++) {
            for (int c = 0; c < 3; c++) {
                for (int y = 0; y < 3; y++) {
                    for (int x = 0; x < 3; x++) {
                        float val = kernels[k][y][x] / 9.0f;
                        conv1WeightsBuffer.put(floatToHalf(val));
                    }
                }
            }
        }
    }

    private void fillConv2Weights() {
        float scale = 0.125f;
        for (int k = 0; k < 8; k++) {
            for (int c = 0; c < 16; c++) {
                for (int y = 0; y < 3; y++) {
                    for (int x = 0; x < 3; x++) {
                        float val;
                        if (y == 1 && x == 1) {
                            val = scale * 2.0f;
                        } else if ((x + y) % 2 == k % 2) {
                            val = scale * 0.5f;
                        } else {
                            val = -scale * 0.25f;
                        }
                        conv2WeightsBuffer.put(floatToHalf(val));
                    }
                }
            }
        }
    }

    private void fillConv3Weights() {
        float[][] rgbWeights = {
            {0.3f, 0.59f, 0.11f},
            {0.25f, 0.5f, 0.25f},
            {0.11f, 0.59f, 0.3f}
        };

        for (int k = 0; k < 3; k++) {
            for (int c = 0; c < 8; c++) {
                for (int y = 0; y < 3; y++) {
                    for (int x = 0; x < 3; x++) {
                        float val;
                        if (y == 1 && x == 1) {
                            val = rgbWeights[k][c % 3];
                        } else {
                            val = rgbWeights[k][c % 3] * 0.1f;
                        }
                        conv3WeightsBuffer.put(floatToHalf(val));
                    }
                }
            }
        }
    }

    private short floatToHalf(float f) {
        int bits = Float.floatToIntBits(f);
        int sign = (bits >>> 16) & 0x8000;
        int exponent = ((bits >>> 23) & 0xFF) - 127 + 15;
        int mantissa = (bits >>> 13) & 0x3FF;

        int floatExponent = (bits >>> 23) & 0xFF;
        int floatMantissa = bits & 0x7FFFFF;

        if (floatExponent == 0xFF) {
            if (floatMantissa != 0) {
                return (short) (sign | 0x7E00);
            }
            return (short) (sign | 0x7C00);
        }

        if (floatExponent == 0) {
            if (floatMantissa == 0) {
                return (short) sign;
            }
            return (short) sign;
        }

        if (exponent <= 0) {
            int shift = 14 - exponent;
            if (shift >= 24) {
                return (short) sign;
            }
            int denormMantissa = (0x400 | mantissa) >> shift;
            return (short) (sign | denormMantissa);
        } else if (exponent >= 31) {
            return (short) (sign | 0x7C00);
        } else {
            return (short) (sign | (exponent << 10) | mantissa);
        }
    }

    private void createConfigUniformBuffer() {
        configUniformBuffer = MemoryUtil.memAlloc(112);
        updateConfigUniformBuffer();
    }

    private void updateConfigUniformBuffer() {
        configUniformBuffer.clear();

        configUniformBuffer.putInt(config.useOfficialSDK ? 1 : 0);
        configUniformBuffer.putInt(FSR3Native.FSR4Facade.isAvailable() ? 1 : 0);
        configUniformBuffer.putInt(detectFP8Support() ? 1 : 0);
        configUniformBuffer.putInt(currentMode == FSR4Mode.LIGHTWEIGHT_CNN ? 1 : 0);
        configUniformBuffer.putFloat(config.sharpness);
        configUniformBuffer.putFloat(config.denoiseStrength);
        configUniformBuffer.putFloat(config.detailBoost);
        configUniformBuffer.putFloat(config.aiConfidence);
        configUniformBuffer.putInt(config.enableEdgeEnhancement ? 1 : 0);
        configUniformBuffer.putInt(config.enableColorCorrection ? 1 : 0);
        configUniformBuffer.putInt(config.enableDetailBoost ? 1 : 0);
        configUniformBuffer.putInt(config.qualityMode);
        configUniformBuffer.putInt(srcWidth);
        configUniformBuffer.putInt(srcHeight);
        configUniformBuffer.putInt(dstWidth);
        configUniformBuffer.putInt(dstHeight);

        configUniformBuffer.flip();
    }

    public boolean dispatchUpscale(long colorTexture, long outputTexture) {
        if (!initialized) {
            LOGGER.error("[FSR4] ");
            return false;
        }

        switch (currentMode) {
            case OFFICIAL_SDK:
                return dispatchOfficialSDK(colorTexture, outputTexture);
            case LIGHTWEIGHT_CNN:
                return dispatchLightweightCNN(colorTexture, outputTexture);
            case BILINEAR:
                return dispatchBilinear(colorTexture, outputTexture);
            default:
                return false;
        }
    }

    private boolean dispatchOfficialSDK(long colorTexture, long outputTexture) {
        return FSR3Native.executeFSR4AIUpscale(
            colorTexture,
            outputTexture,
            srcWidth,
            srcHeight,
            dstWidth,
            dstHeight
        );
    }

    private boolean dispatchLightweightCNN(long colorTexture, long outputTexture) {
        if (vkPipeline == 0) {
            LOGGER.warn("[FSR4] Vulkan ，");
            return dispatchBilinear(colorTexture, outputTexture);
        }

        boolean result = FSR3Native.dispatchLightweightNN(vkPipeline, colorTexture, outputTexture);

        if (!result) {
            LOGGER.warn("[FSR4]  CNN dispatch ，");
            return dispatchBilinear(colorTexture, outputTexture);
        }

        return true;
    }

    private boolean dispatchBilinear(long colorTexture, long outputTexture) {
        if (colorTexture == 0 || outputTexture == 0) {
            LOGGER.error("[FSR4] ：");
            return false;
        }

        int srcWidth = this.srcWidth;
        int srcHeight = this.srcHeight;
        int dstWidth = this.dstWidth;
        int dstHeight = this.dstHeight;

        if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
            LOGGER.error("[FSR4] ：");
            return false;
        }

        int srcFBO = 0;
        int dstFBO = 0;

        try {
            int[] fboBuffer = new int[2];
            org.lwjgl.opengl.GL30.glGenFramebuffers(fboBuffer);
            srcFBO = fboBuffer[0];
            dstFBO = fboBuffer[1];

            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_READ_FRAMEBUFFER, srcFBO);
            org.lwjgl.opengl.GL30.glFramebufferTexture2D(
                org.lwjgl.opengl.GL30.GL_READ_FRAMEBUFFER,
                org.lwjgl.opengl.GL30.GL_COLOR_ATTACHMENT0,
                org.lwjgl.opengl.GL11.GL_TEXTURE_2D,
                (int) colorTexture, 0
            );

            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_DRAW_FRAMEBUFFER, dstFBO);
            org.lwjgl.opengl.GL30.glFramebufferTexture2D(
                org.lwjgl.opengl.GL30.GL_DRAW_FRAMEBUFFER,
                org.lwjgl.opengl.GL30.GL_COLOR_ATTACHMENT0,
                org.lwjgl.opengl.GL11.GL_TEXTURE_2D,
                (int) outputTexture, 0
            );

            org.lwjgl.opengl.GL30.glBlitFramebuffer(
                0, 0, srcWidth, srcHeight,
                0, 0, dstWidth, dstHeight,
                org.lwjgl.opengl.GL11.GL_COLOR_BUFFER_BIT,
                org.lwjgl.opengl.GL11.GL_LINEAR
            );

            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_READ_FRAMEBUFFER, 0);
            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_DRAW_FRAMEBUFFER, 0);

            int error = org.lwjgl.opengl.GL11.glGetError();
            if (error != org.lwjgl.opengl.GL11.GL_NO_ERROR) {
                LOGGER.warn("[FSR4]  GL : 0x{}", Integer.toHexString(error));
            }

            return error == org.lwjgl.opengl.GL11.GL_NO_ERROR;

        } catch (Exception e) {
            LOGGER.error("[FSR4] ", e);
            return false;
        } finally {
            if (srcFBO != 0 || dstFBO != 0) {
                org.lwjgl.opengl.GL30.glDeleteFramebuffers(new int[]{srcFBO, dstFBO});
            }
        }
    }

    private boolean hasComputeShaderSupport() {
        String glVersion = org.lwjgl.opengl.GL11.glGetString(org.lwjgl.opengl.GL11.GL_VERSION);
        if (glVersion != null) {
            String[] parts = glVersion.split(" ");
            for (String part : parts) {
                if (part.matches("\\d+\\.\\d+")) {
                    String[] versionParts = part.split("\\.");
                    int major = Integer.parseInt(versionParts[0]);
                    int minor = versionParts.length > 1 ? Integer.parseInt(versionParts[1]) : 0;
                    int versionNum = major * 100 + minor;
                    return versionNum >= 430;
                }
            }
        }

        String glslVersion = org.lwjgl.opengl.GL11.glGetString(org.lwjgl.opengl.GL20.GL_SHADING_LANGUAGE_VERSION);
        if (glslVersion != null) {
            String[] parts = glslVersion.split(" ");
            for (String part : parts) {
                if (part.matches("\\d+\\.\\d+")) {
                    String[] versionParts = part.split("\\.");
                    int major = Integer.parseInt(versionParts[0]);
                    int minor = versionParts.length > 1 ? Integer.parseInt(versionParts[1]) : 0;
                    int versionNum = major * 100 + minor;
                    return versionNum >= 430;
                }
            }
        }

        return false;
    }

    public void cleanup() {
        if (!initialized) {
            return;
        }

        LOGGER.info("[FSR4]  FSR4 ...");

        if (currentMode == FSR4Mode.OFFICIAL_SDK) {
            try {
                FSR3Native.nativeCleanupOfficialFrameGeneration();
            } catch (UnsatisfiedLinkError e) {
                LOGGER.error("[FSR4] nativeCleanupOfficialFrameGeneration not found", e);
            } catch (Exception e) {
                LOGGER.error("[FSR4] nativeCleanupOfficialFrameGeneration failed", e);
            }
        }

        if (vkPipeline != 0) {
            FSR3Native.destroyLightweightNNPipeline(vkPipeline);
            vkPipeline = 0;
        }

        if (vkPipelineLayout != 0) {
            FSR3Native.destroyLightweightNNPipeline(vkPipelineLayout);
            vkPipelineLayout = 0;
        }

        if (conv1WeightsBuffer != null) {
            MemoryUtil.memFree(conv1WeightsBuffer);
        }
        if (conv2WeightsBuffer != null) {
            MemoryUtil.memFree(conv2WeightsBuffer);
        }
        if (conv3WeightsBuffer != null) {
            MemoryUtil.memFree(conv3WeightsBuffer);
        }

        if (configUniformBuffer != null) {
            MemoryUtil.memFree(configUniformBuffer);
        }

        initialized = false;

        LOGGER.info("[FSR4] FSR4 ");
    }

    public FSR4Mode getCurrentMode() {
        return currentMode;
    }

    public FSR4Mode getBestAvailableMode() {
        return bestAvailableMode;
    }

    public String getFallbackReason() {
        return fallbackReason;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void updateConfig() {
        config.updateFromFSR3Config();
        updateConfigUniformBuffer();
    }
}
