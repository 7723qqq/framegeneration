package com.framegeneration.gpu;

import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import com.framegeneration.config.FSR3Constants;

/**
 * Detects GPU hardware and selects optimal FSR rendering profiles.
 *
 * <p>Identifies the GPU vendor (NVIDIA, AMD, Intel, Apple) and capabilities via OpenGL
 * queries on the render thread, then maps the result to a predefined {@link GPUProfile}
 * with recommended FSR version, sharpness, RCAS, and frame generation settings.</p>
 *
 * <p>Maintains running frame statistics (average/min/max FPS, frame time) and supports
 * forced profile overrides for testing. Designed as a lazy-initialized singleton.</p>
 *
 * @since 1.0.0
 * @author FrameGeneration Team
 */
public class GPUProfileManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/GPUProfileManager");

    private static volatile GPUProfileManager instance;
    private static final Object LOCK = new Object();

    private static final int DEFAULT_VRAM_MB = 4096;
    private static final float FSR_VERSION_2_2 = 2.2f;
    private static final float FSR_VERSION_3_0 = 3.0f;
    private static final float FSR_VERSION_3_1 = 3.1f;

    public enum GPUVendor {
        NVIDIA("NVIDIA"),
        AMD("AMD"),
        INTEL("Intel"),
        APPLE("Apple"),
        UNKNOWN("Unknown");

        public final String name;

        GPUVendor(String name) {
            this.name = name;
        }
    }

    public enum FSRVersion {
        FSR_2_2("FSR 2.2", FSR_VERSION_2_2),
        FSR_3_0("FSR 3.0", FSR_VERSION_3_0),
        FSR_3_1("FSR 3.1", FSR_VERSION_3_1);

        public final String name;
        public final float version;

        FSRVersion(String name, float version) {
            this.name = name;
            this.version = version;
        }
    }

    public static class GPUInfo {
        public GPUVendor vendor;
        public String name;
        public String model;
        public String driverVersion;
        public int vramMB;
        public boolean supportsComputeShaders;
        public boolean supportsFP16;
        public boolean fsrSupported = false;
        public boolean fsr4Supported = false;
    }

    public static class GPUProfile {
        public String name;
        public FSRVersion fsrVersion;
        public float sharpness;
        public boolean enableRCAS;
        public boolean enableFrameGen;
        public int qualityPreset;
    }

    public static class FrameStats {
        public long totalFrames;
        public float averageFPS;
        public float minFPS;
        public float maxFPS;
        public float frameTime;
    }

    private GPUInfo currentGPU;
    private GPUProfile currentProfile;
    private final Map<String, GPUProfile> profiles = new ConcurrentHashMap<>();
    private volatile boolean initialized = false;
    private boolean forceMode = false;
    private float sharpness = 0.5f;
    private FrameStats frameStats = new FrameStats();

    public static GPUProfileManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new GPUProfileManager();
                }
            }
        }
        return instance;
    }

    private GPUProfileManager() {
        initializeProfiles();
    }

    private void initializeProfiles() {
        GPUProfile nvidiaHighEnd = new GPUProfile();
        nvidiaHighEnd.name = "NVIDIA High-End";
        nvidiaHighEnd.fsrVersion = FSRVersion.FSR_3_1;
        nvidiaHighEnd.sharpness = 0.3f;
        nvidiaHighEnd.enableRCAS = true;
        nvidiaHighEnd.enableFrameGen = true;
        nvidiaHighEnd.qualityPreset = 1;
        profiles.put("nvidia_high", nvidiaHighEnd);

        GPUProfile nvidiaMidRange = new GPUProfile();
        nvidiaMidRange.name = "NVIDIA Mid-Range";
        nvidiaMidRange.fsrVersion = FSRVersion.FSR_3_0;
        nvidiaMidRange.sharpness = 0.4f;
        nvidiaMidRange.enableRCAS = true;
        nvidiaMidRange.enableFrameGen = false;
        nvidiaMidRange.qualityPreset = 2;
        profiles.put("nvidia_mid", nvidiaMidRange);

        GPUProfile amdHighEnd = new GPUProfile();
        amdHighEnd.name = "AMD High-End";
        amdHighEnd.fsrVersion = FSRVersion.FSR_3_1;
        amdHighEnd.sharpness = 0.25f;
        amdHighEnd.enableRCAS = true;
        amdHighEnd.enableFrameGen = true;
        amdHighEnd.qualityPreset = 1;
        profiles.put("amd_high", amdHighEnd);

        GPUProfile intelProfile = new GPUProfile();
        intelProfile.name = "Intel Arc";
        intelProfile.fsrVersion = FSRVersion.FSR_3_0;
        intelProfile.sharpness = 0.4f;
        intelProfile.enableRCAS = true;
        intelProfile.enableFrameGen = false;
        intelProfile.qualityPreset = 2;
        profiles.put("intel", intelProfile);
    }

    public void initialize() {
        if (initialized) {
            return;
        }

        LOGGER.info(" GPU Profile Manager...");

        currentGPU = new GPUInfo();
        currentGPU.vendor = GPUVendor.UNKNOWN;
        currentGPU.name = "Unknown GPU";
        currentGPU.model = "Unknown";
        currentGPU.driverVersion = "Unknown";
        currentGPU.vramMB = DEFAULT_VRAM_MB;
        currentGPU.fsrSupported = true;
        currentGPU.fsr4Supported = false;

        selectOptimalProfile();

        initialized = true;

        LOGGER.info("GPU Profile Manager ");
    }

    public void initializeOnRenderThread() {
        if (currentGPU == null) {
            currentGPU = new GPUInfo();
        }

        LOGGER.info("GPU...");

        try {
            String glRenderer = GL11.glGetString(GL11.GL_RENDERER);
            String glVendor = GL11.glGetString(GL11.GL_VENDOR);
            String glVersion = GL11.glGetString(GL11.GL_VERSION);

            LOGGER.info("OpenGL :");
            LOGGER.info("  Vendor: {}", glVendor);
            LOGGER.info("  Renderer: {}", glRenderer);
            LOGGER.info("  Version: {}", glVersion);

            if (glVendor != null && !glVendor.isEmpty()) {
                String vendorLower = glVendor.toLowerCase();
                if (vendorLower.contains("nvidia")) {
                    currentGPU.vendor = GPUVendor.NVIDIA;
                } else if (vendorLower.contains("amd") || vendorLower.contains("ati") || vendorLower.contains("radeon")) {
                    currentGPU.vendor = GPUVendor.AMD;
                } else if (vendorLower.contains("intel")) {
                    currentGPU.vendor = GPUVendor.INTEL;
                } else if (vendorLower.contains("apple")) {
                    currentGPU.vendor = GPUVendor.APPLE;
                }
            }

            if (glRenderer != null && !glRenderer.isEmpty()) {
                currentGPU.name = glRenderer;
                currentGPU.model = glRenderer;
            }

            if (glVersion != null && !glVersion.isEmpty()) {
                currentGPU.driverVersion = glVersion;
            }

            try {
                int vramMB = getVRAMFromOpenGL();
                if (vramMB > 0) {
                    currentGPU.vramMB = vramMB;
                }
            } catch (Exception e) {
                LOGGER.debug(": {}", e.getMessage());
            }

            LOGGER.info("GPU: {} ({})", currentGPU.name, currentGPU.vendor.name);

        } catch (Exception e) {
            LOGGER.error("OpenGL: {}", e.getMessage());
            LOGGER.error(":", e);
        }
    }

    private int getVRAMFromOpenGL() {
        try {
            if (org.lwjgl.opengl.NVXGPUMemoryInfo.GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX > 0) {
                int vramKB = GL11.glGetInteger(org.lwjgl.opengl.NVXGPUMemoryInfo.GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX);
                if (vramKB > 0) {
                    return vramKB / 1024;
                }
            }

            if (org.lwjgl.opengl.ATIMeminfo.GL_VBO_FREE_MEMORY_ATI > 0) {
                int[] values = new int[4];
                org.lwjgl.opengl.GL11.glGetIntegerv(org.lwjgl.opengl.ATIMeminfo.GL_VBO_FREE_MEMORY_ATI, values);
                if (values[0] > 0) {
                    return values[0] / 1024;
                }
            }
        } catch (Exception e) {
            LOGGER.debug(": {}", e.getMessage());
        }
        return -1;
    }

    private void selectOptimalProfile() {
        if (currentGPU == null) {
            currentGPU = new GPUInfo();
            currentGPU.vendor = GPUVendor.UNKNOWN;
        }

        switch (currentGPU.vendor) {
            case NVIDIA:
                currentProfile = profiles.get("nvidia_high");
                break;
            case AMD:
                currentProfile = profiles.get("amd_high");
                break;
            case INTEL:
                currentProfile = profiles.get("intel");
                break;
            default:
                currentProfile = profiles.get("nvidia_mid");
                break;
        }

        if (currentProfile == null) {
            currentProfile = profiles.get("nvidia_mid");
        }

        LOGGER.info(": {}", currentProfile.name);
    }

    public GPUInfo getGPUInfo() {
        return currentGPU;
    }

    public GPUProfile getCurrentProfile() {
        return currentProfile;
    }

    public Map<String, GPUProfile> getAvailableProfiles() {
        return new HashMap<>(profiles);
    }

    public void forceFSR4() {
        if (currentProfile == null) {
            currentProfile = new GPUProfile();
        }
        currentProfile.fsrVersion = FSRVersion.FSR_3_1;
        currentProfile.enableFrameGen = true;
        if (currentGPU != null) {
            currentGPU.fsr4Supported = true;
        }
        LOGGER.info(" FSR4");
    }

    public void forceFSR3() {
        if (currentProfile == null) {
            currentProfile = new GPUProfile();
        }
        currentProfile.fsrVersion = FSRVersion.FSR_3_0;
        currentProfile.enableFrameGen = true;
        LOGGER.info(" FSR3");
    }

    public boolean isForceModeEnabled() {
        return forceMode;
    }

    public void setForceMode(boolean enabled) {
        this.forceMode = enabled;
    }

    public void setSharpness(float sharpness) {
        this.sharpness = Math.max(0.0f, Math.min(1.0f, sharpness));
        if (currentProfile != null) {
            currentProfile.sharpness = this.sharpness;
        }
    }

    public float getSharpness() {
        return sharpness;
    }

    public FrameStats getFrameStats() {
        return frameStats;
    }

    public void updateFrameStats(float deltaTime) {
        frameStats.totalFrames++;
        frameStats.frameTime = deltaTime;

        if (deltaTime > 0) {
            float fps = 1000.0f / deltaTime;
            frameStats.averageFPS = (frameStats.averageFPS * (frameStats.totalFrames - 1) + fps) / frameStats.totalFrames;

            if (frameStats.minFPS == 0 || fps < frameStats.minFPS) {
                frameStats.minFPS = fps;
            }
            if (fps > frameStats.maxFPS) {
                frameStats.maxFPS = fps;
            }
        }
    }

    public void resetToDefaults() {
        forceMode = false;
        sharpness = 0.5f;
        selectOptimalProfile();
        frameStats = new FrameStats();
        LOGGER.info("GPU Profile Manager reset to defaults");
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void cleanup() {
        if (!initialized) {
            return;
        }
        LOGGER.info("GPU Profile Manager cleanup");
        initialized = false;
        currentProfile = null;
        frameStats = new FrameStats();
    }
}
