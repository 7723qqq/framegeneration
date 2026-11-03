package com.framegeneration.fsr3;

import java.nio.file.Path;
import java.util.concurrent.Callable;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.SelfContainedNativeLoader;

/**
 * @brief FSRHardwareManager - manager for framegeneration
 * @details Provides functionality for the FSRHardwareManager module.
 */
public class FSRHardwareManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSRHardwareManager");

    private static final int VK_API_VERSION_1_2 = (1 << 22) | (2 << 12);
    private static final int VK_API_VERSION_1_3 = (1 << 22) | (3 << 12);

    private static final int VENDOR_ID_AMD = 0x1002;
    private static final int VENDOR_ID_NVIDIA = 0x10DE;
    private static final int VENDOR_ID_INTEL = 0x8086;

    private static volatile FSRHardwareManager instance;
    private static final Object LOCK = new Object();

    private static native boolean nativeIsFP8Supported();
    private static native boolean nativeIsFP16Supported();
    private static native int nativeGetVulkanDeviceProperties(int[] outProps);
    private static native long nativeGetDeviceMemorySize();

    public enum GPUVendor {
        UNKNOWN(0),
        AMD(1),
        NVIDIA(2),
        INTEL(3),
        APPLE(4),
        ARM(5),
        QUALCOMM(6);

        private final int value;
        GPUVendor(int value) { this.value = value; }
        public int getValue() { return value; }

        public static GPUVendor fromValue(int value) {
            for (GPUVendor vendor : values()) {
                if (vendor.value == value) return vendor;
            }
            return UNKNOWN;
        }
    }

    public enum FSRVersion {
        FSR1(1, "FSR 1.0"),
        FSR2(2, "FSR 2.0"),
        FSR3(3, "FSR 3.0"),
        FSR4(4, "FSR 4.0");

        private final int value;
        private final String name;
        FSRVersion(int value, String name) {
            this.value = value;
            this.name = name;
        }
        public int getValue() { return value; }
        public String getName() { return name; }

        public static FSRVersion fromValue(int value) {
            for (FSRVersion version : values()) {
                if (version.value == value) return version;
            }
            return FSR2;
        }
    }

    public static class GPUInfo {
        public GPUVendor vendor = GPUVendor.UNKNOWN;
        public String name = "Unknown";
        public String driverVersion = "Unknown";
        public String apiVersion = "Unknown";

        public int vendorId = 0;
        public int deviceId = 0;

        public boolean isDiscrete = false;
        public boolean isIntegrated = false;

        public long dedicatedVideoMemory = 0;
        public long sharedSystemMemory = 0;

        public boolean supportsVulkan12 = false;
        public boolean supportsVulkan13 = false;
        public boolean supportsFP16 = false;
        public boolean supportsFP8 = false;
        public boolean supportsTensorCores = false;
        public boolean supportsMatrixCores = false;

        public boolean recommendedFSR4 = false;
        public boolean recommendedFSR3 = false;
        public boolean recommendedFSR2 = false;
        public boolean recommendedFSR1 = false;

        public FSRVersion recommendedVersion = FSRVersion.FSR2;
        public FSRVersion maxSupportedVersion = FSRVersion.FSR2;

        public String getVendorName() {
            return vendor.name();
        }

        public String getMemoryInfo() {
            long vramMB = dedicatedVideoMemory / (1024 * 1024);
            long sharedMB = sharedSystemMemory / (1024 * 1024);
            return String.format("VRAM: %d MB, Shared: %d MB", vramMB, sharedMB);
        }
    }

    public static class HardwareDetectionResult {
        public boolean success = false;
        public String errorMessage = "";

        public GPUInfo primaryGPU = new GPUInfo();

        public FSRVersion selectedVersion = FSRVersion.FSR2;
        public String selectionReason = "";

        public boolean needsFallback = false;
        public FSRVersion fallbackVersion = FSRVersion.FSR1;
    }

    private GPUInfo primaryGPU = new GPUInfo();
    private FSRVersion selectedVersion = FSRVersion.FSR2;
    private volatile boolean initialized = false;
    private boolean nativeLoaded = false;

    private final Object lock = new Object();

    public static FSRHardwareManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSRHardwareManager();
                }
            }
        }
        return instance;
    }

    private FSRHardwareManager() {
        try {
            Path dllPath = SelfContainedNativeLoader.extractAndLoadLibrary(FSR3Constants.FSR_NATIVE_DLL);
            nativeLoaded = (dllPath != null);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native library not loaded for hardware detection: {}", e.getMessage());
            nativeLoaded = false;
        } catch (Exception e) {
            LOGGER.warn("Native library load failed: {}", e.getMessage());
            nativeLoaded = false;
        }
    }

    private static boolean nativeIsFP8SupportedSafe() {
        try {
            return nativeIsFP8Supported();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("nativeIsFP8Supported: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.warn("nativeIsFP8Supported failed: {}", e.getMessage());
            return false;
        }
    }

    private static boolean nativeIsFP16SupportedSafe() {
        try {
            return nativeIsFP16Supported();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("nativeIsFP16Supported: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.warn("nativeIsFP16Supported failed: {}", e.getMessage());
            return false;
        }
    }

    private static int[] nativeGetVulkanDevicePropertiesSafe() {
        int[] props = new int[4];
        try {
            int result = nativeGetVulkanDeviceProperties(props);
            if (result != 0) {
                return props;
            }
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("nativeGetVulkanDeviceProperties: {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.warn("nativeGetVulkanDeviceProperties failed: {}", e.getMessage());
        }
        return props;
    }

    private static long nativeGetDeviceMemorySizeSafe() {
        try {
            return nativeGetDeviceMemorySize();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("nativeGetDeviceMemorySize: {}", e.getMessage());
            return 0L;
        } catch (Exception e) {
            LOGGER.warn("nativeGetDeviceMemorySize failed: {}", e.getMessage());
            return 0L;
        }
    }

    public HardwareDetectionResult detectHardware() {
        synchronized (lock) {
            HardwareDetectionResult result = new HardwareDetectionResult();

            LOGGER.info("Starting hardware detection...");

            try {
                detectHardwareWithNative();
                result.success = true;

                determineRecommendedVersion();

                result.primaryGPU = primaryGPU;
                result.selectedVersion = selectedVersion;
                result.selectionReason = buildSelectionReason();

                initialized = true;

                LOGGER.info("Hardware detection complete:");
                LOGGER.info("  GPU: {} ({})", primaryGPU.name, primaryGPU.getVendorName());
                LOGGER.info("  Memory: {}", primaryGPU.getMemoryInfo());
                LOGGER.info("  Vulkan 1.2: {}, Vulkan 1.3: {}",
                    primaryGPU.supportsVulkan12, primaryGPU.supportsVulkan13);
                LOGGER.info("  FP16: {}, FP8: {}", primaryGPU.supportsFP16, primaryGPU.supportsFP8);
                LOGGER.info("  Recommended FSR: {}", selectedVersion.getName());

            } catch (Exception e) {
                result.errorMessage = "Detection failed: " + e.getMessage();
                LOGGER.error("Hardware detection failed", e);
            }

            return result;
        }
    }

    private void detectHardwareWithNative() {
        LOGGER.info("Detecting hardware with native Vulkan...");

        if (nativeLoaded) {
            int[] props = nativeGetVulkanDevicePropertiesSafe();
            if (props != null && props[0] != 0) {
                primaryGPU.vendorId = props[0];
                primaryGPU.deviceId = props[1];
                primaryGPU.supportsVulkan12 = props[2] != 0;
                primaryGPU.supportsVulkan13 = props[3] != 0;

                primaryGPU.vendor = GPUVendor.fromValue(primaryGPU.vendorId);

                LOGGER.info("Native Vulkan detection: vendor=0x{}, device=0x{}, vk12={}, vk13={}",
                    Integer.toHexString(primaryGPU.vendorId), Integer.toHexString(primaryGPU.deviceId),
                    primaryGPU.supportsVulkan12, primaryGPU.supportsVulkan13);

                primaryGPU.supportsFP8 = nativeIsFP8SupportedSafe();
                primaryGPU.supportsFP16 = nativeIsFP16SupportedSafe();

                LOGGER.info("Native FP8 support: {}, FP16 support: {}",
                    primaryGPU.supportsFP8, primaryGPU.supportsFP16);

                long memSize = nativeGetDeviceMemorySizeSafe();
                if (memSize > 0) {
                    primaryGPU.dedicatedVideoMemory = memSize;
                }

                if (primaryGPU.name.equals("Unknown") || primaryGPU.name.isEmpty()) {
                    detectGPUNameFromRenderer();
                }
                return;
            }
        }

        LOGGER.info("Falling back to OpenGL detection...");
        detectHardwareFallback();
    }

    private void detectGPUNameFromRenderer() {
        // OpenGL requires active context on calling thread.
        // This method may be called from non-render thread.
        // GPU name will be detected via Vulkan when available.
        LOGGER.info("GPU name detection deferred to render thread");
    }

    private void detectHardwareFallback() {
        LOGGER.info("...");

        String gpuRenderer = "Unknown";
        String gpuVendor = "Unknown";

        // OpenGL calls require an active OpenGL context on the calling thread.
        // This method is called from FSR3-ContextInit thread which doesn't have one.
        // Skip OpenGL detection to avoid FATAL ERROR crashes.
        LOGGER.info("OpenGL detection skipped (requires render thread context)");
        LOGGER.info("Using basic hardware detection");

        primaryGPU.name = gpuRenderer != null ? gpuRenderer : "Unknown";

        if (gpuVendor != null) {
            String vendorUpper = gpuVendor.toUpperCase();
            if (vendorUpper.contains("NVIDIA")) {
                primaryGPU.vendor = GPUVendor.NVIDIA;
                primaryGPU.vendorId = VENDOR_ID_NVIDIA;
            } else if (vendorUpper.contains("AMD") || vendorUpper.contains("ATI")) {
                primaryGPU.vendor = GPUVendor.AMD;
                primaryGPU.vendorId = VENDOR_ID_AMD;
            } else if (vendorUpper.contains("INTEL")) {
                primaryGPU.vendor = GPUVendor.INTEL;
                primaryGPU.vendorId = VENDOR_ID_INTEL;
            }
        }

        if (gpuRenderer != null) {
            String rendererUpper = gpuRenderer.toUpperCase();
            primaryGPU.isDiscrete = rendererUpper.contains("RTX") ||
                                    rendererUpper.contains("GTX") ||
                                    rendererUpper.contains("RX ") ||
                                    rendererUpper.contains("ARC");
            primaryGPU.isIntegrated = !primaryGPU.isDiscrete &&
                                      (rendererUpper.contains("INTEGRATED") ||
                                       rendererUpper.contains("UHD") ||
                                       rendererUpper.contains("IRIS") ||
                                       rendererUpper.contains("VEGA"));
        }

        // OpenGL version check requires render thread context - use gpuRenderer info instead
        if (gpuRenderer != null) {
            String rendererUpper = gpuRenderer.toUpperCase();
            // RTX 20+ and GTX 16+ support Vulkan 1.2
            primaryGPU.supportsVulkan12 = rendererUpper.contains("RTX") ||
                                          rendererUpper.contains("GTX 16") ||
                                          rendererUpper.contains("GTX 20") ||
                                          (primaryGPU.vendor == GPUVendor.NVIDIA);
        }

        LOGGER.info(": {} ({})", primaryGPU.name, primaryGPU.getVendorName());
    }

    private void determineRecommendedVersion() {
        primaryGPU.recommendedFSR1 = true;

        switch (primaryGPU.vendor) {
            case AMD:
                determineAMDRecommendedVersion();
                break;
            case NVIDIA:
                determineNVIDIARecommendedVersion();
                break;
            case INTEL:
                determineIntelRecommendedVersion();
                break;
            default:
                primaryGPU.recommendedFSR2 = primaryGPU.supportsVulkan12;
                primaryGPU.recommendedVersion = primaryGPU.supportsVulkan12 ? FSRVersion.FSR2 : FSRVersion.FSR1;
                break;
        }

        selectedVersion = primaryGPU.recommendedVersion;
        primaryGPU.maxSupportedVersion = determineMaxSupportedVersion();
    }

    private void determineAMDRecommendedVersion() {
        String nameUpper = primaryGPU.name.toUpperCase();

        if (nameUpper.contains("RX 90") || nameUpper.contains("RX90")) {
            primaryGPU.recommendedFSR4 = primaryGPU.supportsFP8;
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = primaryGPU.recommendedFSR4 ? FSRVersion.FSR4 : FSRVersion.FSR3;
            primaryGPU.supportsMatrixCores = true;
            LOGGER.info(" AMD RX 9000  (RDNA 4)，FSR 4.0 : {}", primaryGPU.recommendedFSR4);
        }
        else if (nameUpper.contains("RX 7") || nameUpper.contains("RX7")) {
            primaryGPU.recommendedFSR4 = primaryGPU.supportsFP8;
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = primaryGPU.recommendedFSR4 ? FSRVersion.FSR4 : FSRVersion.FSR3;
        }
        else if (nameUpper.contains("RX 6") || nameUpper.contains("RX6")) {
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR3;
        }
        else if (nameUpper.contains("RX 5") || nameUpper.contains("RX5") ||
                 nameUpper.contains("VEGA")) {
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR2;
        }
        else {
            determineVersionByCapabilities();
        }
    }

    private void determineNVIDIARecommendedVersion() {
        String nameUpper = primaryGPU.name.toUpperCase();

        if (nameUpper.contains("RTX 50") || nameUpper.contains("RTX50")) {
            primaryGPU.recommendedFSR4 = primaryGPU.supportsFP8;
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = primaryGPU.recommendedFSR4 ? FSRVersion.FSR4 : FSRVersion.FSR3;
            primaryGPU.supportsTensorCores = true;
            LOGGER.info(" NVIDIA RTX 50  (Blackwell)，FSR 4.0 : {}", primaryGPU.recommendedFSR4);
        }
        else if (nameUpper.contains("RTX 40") || nameUpper.contains("RTX40")) {
            primaryGPU.recommendedFSR4 = primaryGPU.supportsFP8;
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = primaryGPU.recommendedFSR4 ? FSRVersion.FSR4 : FSRVersion.FSR3;
            primaryGPU.supportsTensorCores = true;
        }
        else if (nameUpper.contains("RTX 30") || nameUpper.contains("RTX30") ||
                 nameUpper.contains("RTX 20") || nameUpper.contains("RTX20")) {
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR3;
            primaryGPU.supportsTensorCores = true;
        }
        else if (nameUpper.contains("GTX 16") || nameUpper.contains("GTX16") ||
                 nameUpper.contains("GTX 10") || nameUpper.contains("GTX10")) {
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR2;
        }
        else {
            determineVersionByCapabilities();
        }
    }

    private void determineIntelRecommendedVersion() {
        String nameUpper = primaryGPU.name.toUpperCase();

        if (nameUpper.contains("ARC B") || nameUpper.contains("ARCB")) {
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR3;
            LOGGER.info(" Intel Arc B  (Battlemage)， FSR 3.0");
        }
        else if (nameUpper.contains("ARC")) {
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR2;
        }
        else {
            determineVersionByCapabilities();
        }
    }

    private void determineVersionByCapabilities() {
        LOGGER.info(" FSR ");

        long vramMB = primaryGPU.dedicatedVideoMemory / (1024 * 1024);

        if (primaryGPU.supportsFP8 && primaryGPU.supportsVulkan12) {
            primaryGPU.recommendedFSR4 = true;
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR4;
            LOGGER.info(" FP8， FSR 4.0");
            return;
        }

        if (primaryGPU.supportsVulkan12 && vramMB >= 4096) {
            primaryGPU.recommendedFSR3 = true;
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR3;
            LOGGER.info(" Vulkan 1.2+  4GB+ ， FSR 3.0");
            return;
        }

        if (primaryGPU.supportsVulkan12 || vramMB >= 2048) {
            primaryGPU.recommendedFSR2 = true;
            primaryGPU.recommendedVersion = FSRVersion.FSR2;
            LOGGER.info("， FSR 2.0");
            return;
        }

        primaryGPU.recommendedVersion = FSRVersion.FSR1;
        LOGGER.info("， FSR 1.0");
    }

    private FSRVersion determineMaxSupportedVersion() {
        if (primaryGPU.recommendedFSR4) return FSRVersion.FSR4;
        if (primaryGPU.recommendedFSR3) return FSRVersion.FSR3;
        if (primaryGPU.recommendedFSR2) return FSRVersion.FSR2;
        return FSRVersion.FSR1;
    }

    private String buildSelectionReason() {
        StringBuilder reason = new StringBuilder();
        reason.append("GPU: ").append(primaryGPU.name);
        reason.append(" (").append(primaryGPU.getVendorName()).append("), ");
        reason.append("Vulkan 1.2: ").append(primaryGPU.supportsVulkan12);
        return reason.toString();
    }

    public synchronized boolean isFSRVersionSupported(FSRVersion version) {
        switch (version) {
            case FSR1: return true;
            case FSR2: return primaryGPU.recommendedFSR2 || primaryGPU.recommendedFSR3 || primaryGPU.recommendedFSR4;
            case FSR3: return primaryGPU.recommendedFSR3 || primaryGPU.recommendedFSR4;
            case FSR4: return primaryGPU.recommendedFSR4;
            default: return false;
        }
    }

    public String getNVIDIACompatibilityReport() {
        if (primaryGPU.vendor != GPUVendor.NVIDIA) {
            return " GPU  NVIDIA ";
        }

        StringBuilder report = new StringBuilder();
        report.append("NVIDIA GPU \n");
        report.append("========================\n");
        report.append("GPU: ").append(primaryGPU.name).append("\n");
        report.append(": ").append(primaryGPU.driverVersion).append("\n");
        report.append(": ").append(primaryGPU.getMemoryInfo()).append("\n");
        report.append("\n");
        report.append("FSR :\n");
        report.append("  FSR 1.0: \n");
        report.append("  FSR 2.0: ").append(primaryGPU.recommendedFSR2 ? "" : "").append("\n");
        report.append("  FSR 3.0: ").append(primaryGPU.recommendedFSR3 ? "" : "").append("\n");
        report.append("  FSR 4.0: ").append(primaryGPU.recommendedFSR4 ? "" : "").append("\n");
        report.append("\n");
        report.append("Tensor Core: ").append(primaryGPU.supportsTensorCores ? "" : "").append("\n");
        report.append(": ").append(selectedVersion.getName()).append("\n");

        return report.toString();
    }

    public String getAMDCapabilityReport() {
        if (primaryGPU.vendor != GPUVendor.AMD) {
            return " GPU  AMD ";
        }

        StringBuilder report = new StringBuilder();
        report.append("AMD GPU \n");
        report.append("==================\n");
        report.append("GPU: ").append(primaryGPU.name).append("\n");
        report.append(": ").append(primaryGPU.driverVersion).append("\n");
        report.append(": ").append(primaryGPU.getMemoryInfo()).append("\n");
        report.append("\n");
        report.append("FSR :\n");
        report.append("  FSR 1.0: \n");
        report.append("  FSR 2.0: ").append(primaryGPU.recommendedFSR2 ? "" : "").append("\n");
        report.append("  FSR 3.0: ").append(primaryGPU.recommendedFSR3 ? "" : "").append("\n");
        report.append("  FSR 4.0: ").append(primaryGPU.recommendedFSR4 ? "" : "").append("\n");
        report.append("\n");
        report.append("Matrix Core: ").append(primaryGPU.supportsMatrixCores ? "" : "").append("\n");
        report.append(": ").append(selectedVersion.getName()).append("\n");

        return report.toString();
    }

    public synchronized GPUInfo getPrimaryGPU() { return primaryGPU; }
    public synchronized FSRVersion getSelectedVersion() { return selectedVersion; }
    public boolean isInitialized() { return initialized; }
    public boolean isNVIDIA() { return primaryGPU.vendor == GPUVendor.NVIDIA; }
    public boolean isAMD() { return primaryGPU.vendor == GPUVendor.AMD; }
    public boolean isIntel() { return primaryGPU.vendor == GPUVendor.INTEL; }

    public static String getGPUName() {
        FSRHardwareManager manager = getInstance();
        if (manager.isInitialized()) {
            return manager.getPrimaryGPU().name;
        }

        // Cannot call OpenGL from non-render thread.
        // Return "Unknown" - GPU name will be detected later.
        return "Unknown";
    }
}
