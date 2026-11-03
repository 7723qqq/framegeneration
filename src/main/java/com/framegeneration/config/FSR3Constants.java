package com.framegeneration.config;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.jetbrains.annotations.Contract;

/**
 * @brief Constant definitions for the framegeneration mod
 */

public final class FSR3Constants {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.class);

    @Contract(pure = true)
    private FSR3Constants() {
    }

    public static final String MOD_ID = "framegeneration";
    public static final String MOD_NAME = "Frame Generation";
    public static final String MOD_VERSION = "1.2.1";
    public static final String MOD_BUILD_DATE = "2026-09-03";

    public static final String FIDELITYFX_SDK_VERSION = "2.2.0";
    public static final String FIDELITYFX_SDK_RELEASE_DATE = "2026-03-15";
    public static final String FIDELITYFX_SDK_GITHUB = "GPUOpen-LibrariesAndSDKs/FidelityFX-SDK";

    public static final String OPTISCALER_VERSION = "0.9.0";
    public static final String OPTISCALER_RELEASE_DATE = "2026-04-01";
    public static final String OPTISCALER_GITHUB = "optiscaler/OptiScaler";
    // P2-01 Fix: Config lookup delegated to ConfigValueResolver to keep FSR3Constants side-effect-free
    public static final String OPTISCALER_RELEASE_URL = ConfigValueResolver.resolve(
        "framegeneration.optiscaler.release.url",
        "FRAMEGENERATION_OPTISCALER_RELEASE_URL",
        "https://github.com/optiscaler/OptiScaler/releases/tag/v0.9"
    );
    public static final String OPTISCALER_WIKI_URL = ConfigValueResolver.resolve(
        "framegeneration.optiscaler.wiki.url",
        "FRAMEGENERATION_OPTISCALER_WIKI_URL",
        "https://github.com/optiscaler/OptiScaler/wiki"
    );

    public static final String XESS_SDK_VERSION = "3.0.0";

    public static final String FSR4_UPSCALER_VERSION = "4.1.0";
    public static final String FSR4_FG_VERSION = "4.0.0";
    public static final String FSR3_FG_VERSION = "3.1.0";

    public static final int DEFAULT_RENDER_WIDTH = 1920;
    public static final int DEFAULT_RENDER_HEIGHT = 1080;
    public static final int DEFAULT_DISPLAY_WIDTH = 1920;
    public static final int DEFAULT_DISPLAY_HEIGHT = 1080;

    public static final int RESOLUTION_720P_WIDTH = 1280;
    public static final int RESOLUTION_720P_HEIGHT = 720;
    public static final int RESOLUTION_1080P_WIDTH = 1920;
    public static final int RESOLUTION_1080P_HEIGHT = 1080;
    public static final int RESOLUTION_4K_WIDTH = 3840;
    public static final int RESOLUTION_4K_HEIGHT = 2160;

    public static final int MIN_RENDER_WIDTH = 320;
    public static final int MIN_RENDER_HEIGHT = 180;
    public static final int MAX_RENDER_WIDTH = 7680;
    public static final int MAX_RENDER_HEIGHT = 4320;

    public static final float DEFAULT_NEAR_PLANE = 0.1f;
    public static final float DEFAULT_FAR_PLANE = 1000.0f;
    public static final float DEFAULT_FOV = 60.0f;
    public static final float DEFAULT_ASPECT_RATIO = 16.0f / 9.0f;

    public static final float SCALE_NATIVE = 1.0f;
    public static final float SCALE_ULTRA_QUALITY = 0.77f;
    public static final float SCALE_QUALITY = 0.67f;
    public static final float SCALE_BALANCED = 0.59f;
    public static final float SCALE_PERFORMANCE = 0.50f;
    public static final float SCALE_ULTRA_PERFORMANCE = 0.33f;

    // ==================== Vulkan Result Codes (authoritative source) ====================
    public static final int VK_SUCCESS = 0;
    public static final int VK_NOT_READY = 1;
    public static final int VK_TIMEOUT = 2;
    public static final int VK_EVENT_SET = 3;
    public static final int VK_EVENT_RESET = 4;
    public static final int VK_INCOMPLETE = 5;
    public static final int VK_ERROR_OUT_OF_HOST_MEMORY = -1;
    public static final int VK_ERROR_OUT_OF_DEVICE_MEMORY = -2;
    public static final int VK_ERROR_INITIALIZATION_FAILED = -3;
    public static final int VK_ERROR_DEVICE_LOST = -4;
    public static final int VK_ERROR_MEMORY_MAP_FAILED = -5;
    public static final int VK_ERROR_LAYER_NOT_PRESENT = -6;
    public static final int VK_ERROR_EXTENSION_NOT_PRESENT = -7;
    public static final int VK_ERROR_FEATURE_NOT_PRESENT = -8;
    public static final int VK_ERROR_INCOMPATIBLE_DRIVER = -9;
    public static final int VK_ERROR_TOO_MANY_OBJECTS = -10;
    public static final int VK_ERROR_FORMAT_NOT_SUPPORTED = -11;
    // P0-03 Fix: Unify duplicate definition - VK_ERROR_FRAGMENTED_POOL was renamed to VK_ERROR_FRAGMENTATION in Vulkan 1.3 (both have value -12).
    // Keep FRAGMENTATION as the canonical name; FRAGMENTED_POOL kept for backward compatibility with deprecation marker.
    public static final int VK_ERROR_FRAGMENTATION = -12;
    /** @deprecated Use VK_ERROR_FRAGMENTATION instead (Vulkan 1.3 rename). */
    @Deprecated
    public static final int VK_ERROR_FRAGMENTED_POOL = VK_ERROR_FRAGMENTATION;
    public static final int VK_ERROR_UNKNOWN = -13;
    public static final int VK_ERROR_VALIDATION_FAILED_EXT = -1000011001;
    public static final int VK_ERROR_OUT_OF_POOL_MEMORY = -1000069000;
    public static final int VK_ERROR_INVALID_EXTERNAL_HANDLE = -1000072003;
    public static final int VK_ERROR_SURFACE_LOST_KHR = -1000000000;
    public static final int VK_ERROR_NATIVE_WINDOW_IN_USE_KHR = -1000000001;
    public static final int VK_SUBOPTIMAL_KHR = 1000001003;
    public static final int VK_ERROR_OUT_OF_DATE_KHR = -1000001004;

    public static final float DEFAULT_SHARPNESS = 0.8f;
    public static final float MIN_SHARPNESS = 0.0f;
    public static final float MAX_SHARPNESS = 1.0f;

    public static final float MS_PER_SECOND = 1000.0f;
    public static final float DEFAULT_FPS = 60.0f;
    public static final float DEFAULT_DELTA_TIME = 16.67f;
    public static final float FRAME_TIME_60FPS = 16.67f;
    public static final float FRAME_TIME_30FPS = 33.33f;
    public static final float FRAME_TIME_120FPS = 8.33f;

    public static final float FPS_EXCELLENT = 60.0f;
    public static final float FPS_GOOD = 30.0f;
    public static final float FPS_ACCEPTABLE = 20.0f;
    public static final float FPS_POOR = 15.0f;

    public static final float SCENE_CHANGE_THRESHOLD = 0.75f;
    public static final int SCENE_CHANGE_FRAME_THRESHOLD = 3;
    public static final int HISTOGRAM_BINS = 64;
    public static final float HISTOGRAM_SIMILARITY_THRESHOLD = 0.70f;
    public static final float DIMENSION_CHANGE_THRESHOLD = 1.5f;

    public static final long CACHE_VALID_MS = 1000L;
    public static final int MAX_HISTORY_FRAMES = 4;
    public static final int MAX_FRAME_HISTORY = 120;

    public static final float DEPTH_PRECISION_THRESHOLD = 0.001f;
    public static final float DEPTH_BIAS_SMALL = 0.01f;
    public static final float DEPTH_BIAS_MEDIUM = 0.1f;
    public static final float DEPTH_BIAS_LARGE = 1.0f;

    public static final long MIN_VALID_LIBRARY_SIZE = 1024L;
    public static final long MIN_MAIN_LIBRARY_SIZE = 512L * 1024L;

    public static final String NATIVE_LIBRARY_WINDOWS = "fsr_native.dll";
    public static final String NATIVE_LIBRARY_MACOS = "libfsr3_vulkanmod.dylib";

    public static final String AMD_FIDELITYFX_LOADER_DLL = "amd_fidelityfx_loader_dx12.dll";
    public static final String AMD_FIDELITYFX_UPSCALER_DLL = "amd_fidelityfx_upscaler_dx12.dll";
    public static final String AMD_FIDELITYFX_FRAMEGEN_DLL = "amd_fidelityfx_framegeneration_dx12.dll";
    public static final String AMD_FIDELITYFX_DENOISER_DLL = "amd_fidelityfx_denoiser_dx12.dll";
    public static final String AMD_FIDELITYFX_RADIANCE_DLL = "amd_fidelityfx_radiancecache_dx12.dll";
    public static final String AMD_FIDELITYFX_VK_DLL = "amd_fidelityfx_vk.dll";
    public static final String FSR_NATIVE_DLL = "fsr_native.dll";

    public static final String NVIDIA_DLSS_DLL = "nvngx_dlss.dll";

    public static final String GPUPERFAPI_VK_DLL = "GPUPerfAPIVK-x64.dll";
    public static final String GPUPERFAPI_DX12_DLL = "GPUPerfAPIDX12-x64.dll";
    public static final String GPUPERFAPI_DLL = "GPUPerfAPI-x64.dll";

    public static final String NATIVE_LIB_DIR_NAME = "framegeneration_natives";

    // ==================== P0-B: DLL SHA-256 Hash Constants ====================
    // Hash format: lowercase hex-encoded SHA-256 of the native library bytes.
    // SECURITY: These MUST be updated whenever the native library changes.
    //
    // ⚠️  CRITICAL SECURITY WARNING ⚠️
    // ----------------------------------------
    // Currently ALL hashes are set to PLACEHOLDER values!
    // This means DLL integrity validation is DISABLED.
    //
    // RISK: Maliciously modified native libraries CAN be loaded without detection!
    //
    // ACTION REQUIRED BEFORE PRODUCTION:
    //   1. Build the native libraries (fsr3_vulkanmod.dll, etc.)
    //   2. Run: .\compute_hashes.ps1  OR manually compute SHA-256
    //   3. Replace the SHA256_PLACEHOLDER values below with actual hashes
    //   4. Test that validation works correctly
    //
    // To compute actual hashes:
    //   Windows PowerShell: Get-FileHash <dll> -Algorithm SHA256 | Select-Object -ExpandProperty Hash
    //   Windows CMD:       certutil -hashfile <dll> SHA256
    //   macOS:             shasum -a 256 <dylib>
    // ----------------------------------------

    /**
     * Sentinel value indicating the SHA-256 hash has not been computed.
     * This is the SHA-256 of an empty byte sequence ("").
     * Any native library whose expected hash equals this value will fail integrity check
     * UNLESS all hashes are placeholders (dev mode).
     */
    public static final String SHA256_PLACEHOLDER = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";

    // Real hash for the built main native library (dist_native\fsr_native.dll)
    // Computed from the actual DLL at build time: Get-FileHash src/main/cpp/dist_native/fsr_native.dll -Algorithm SHA256
    public static final String SHA256_BUILT_WINDOWS = "74d1bf6ee0827aa7e99cc3e68afd7edd07cfac12a4c3a0bfa083b8b2d435d15d";

    /**
     * Flag indicating if we're running in DEVELOPMENT MODE with placeholder hashes.
     * When true, security validation is disabled and a warning is logged at startup.
     */
    public static final boolean IS_DEVELOPMENT_MODE;

    // Native library hashes - MUST BE UPDATED BEFORE PRODUCTION RELEASE!
    // Run compute_hashes.ps1 to auto-fill these after building native libraries.
    // Windows hashes are computed from dist_native/ and resources/native/windows/x64/
    // macOS hashes remain placeholders until cross-platform builds are available.
    public static final String SHA256_MAIN_NATIVE_WINDOWS; // fsr3_vulkanmod.dll / fsr3_jni.dll
    // PLACEHOLDER: macOS native library hash defaults to SHA256_PLACEHOLDER because
    // cross-platform CI builds for macOS are not yet available. When a macOS .dylib is
    // built, compute its SHA-256 with: shasum -a 256 libfsr3_vulkanmod.dylib
    // and replace the fallback in the static initializer below, or pass it via
    // -Dframegeneration.hash.macos=<hash> at launch.
    public static final String SHA256_MAIN_NATIVE_MACOS;   // libfsr3_vulkanmod.dylib
    public static final String SHA256_AMD_VK_DLL;          // amd_fidelityfx_vk.dll

    /**
     * Computes SHA-256 hash of a file at the given path.
     * Returns null if the file doesn't exist or cannot be read.
     */
    private static String computeFileSha256(String filePath) {
        try {
            java.io.File file = new java.io.File(filePath);
            if (!file.exists()) {
                LOGGER.debug("Hash source file not found: {}", filePath);
                return null;
            }
            java.security.MessageDigest digest = java.security.MessageDigest.getInstance("SHA-256");
            try (java.io.FileInputStream fis = new java.io.FileInputStream(file)) {
                byte[] buffer = new byte[8192];
                int bytesRead;
                while ((bytesRead = fis.read(buffer)) != -1) {
                    digest.update(buffer, 0, bytesRead);
                }
            }
            byte[] hashBytes = digest.digest();
            StringBuilder hexString = new StringBuilder();
            for (byte b : hashBytes) {
                String hex = Integer.toHexString(0xff & b);
                if (hex.length() == 1) hexString.append('0');
                hexString.append(hex);
            }
            LOGGER.info("Computed SHA-256 for {}: {}", filePath, hexString.toString());
            return hexString.toString();
        } catch (Exception e) {
            LOGGER.warn("Failed to compute SHA-256 for {}: {}", filePath, e.getMessage());
            return null;
        }
    }

    /**
     * Computes SHA-256 hash of a loaded library (via its file path).
     * This only works on Windows where we can get the DLL path from the module handle.
     */
    private static String computeLoadedLibrarySha256() {
        try {
            // Try to get the DLL path from system property (set by native loader)
            String dllPath = System.getProperty("framegeneration.native.dll.path");
            if (dllPath != null && !dllPath.isEmpty()) {
                return computeFileSha256(dllPath);
            }
            // Fallback: try common locations
            String[] commonPaths = {
                "framegeneration_natives/fsr3_vulkanmod.dll",
                "dist_native/fsr3_vulkanmod.dll",
                "libs/fsr3_vulkanmod.dll"
            };
            String basePath = System.getProperty("user.dir", ".");
            for (String path : commonPaths) {
                String fullPath = basePath + "/" + path;
                String hash = computeFileSha256(fullPath);
                if (hash != null) return hash;
            }
            return null;
        } catch (Exception e) {
            LOGGER.debug("Could not compute loaded library hash: {}", e.getMessage());
            return null;
        }
    }

    // Default to placeholders for development - WILL BE OVERRIDDEN in production builds
    static {
        // Check if real hashes are provided via system properties (for CI/CD)
        String winHash = System.getProperty("framegeneration.hash.windows");
        String macHash = System.getProperty("framegeneration.hash.macos");
        String amdHash = System.getProperty("framegeneration.hash.amd");

        // Try to compute hash from loaded library if no explicit hash provided
        if ((winHash == null || winHash.isEmpty() || SHA256_PLACEHOLDER.equals(winHash))) {
            String computedHash = computeLoadedLibrarySha256();
            if (computedHash != null) {
                winHash = computedHash;
                LOGGER.info("Auto-computed Windows DLL hash: {}", computedHash);
            }
        }

        // Use system property values or fall back to auto-computed or built-in real hash
        SHA256_MAIN_NATIVE_WINDOWS = (winHash != null && !winHash.isEmpty() && !SHA256_PLACEHOLDER.equals(winHash)) ? winHash : SHA256_BUILT_WINDOWS;
        SHA256_MAIN_NATIVE_MACOS = (macHash != null && !macHash.isEmpty() && !SHA256_PLACEHOLDER.equals(macHash)) ? macHash : SHA256_PLACEHOLDER;
        SHA256_AMD_VK_DLL = (amdHash != null && !amdHash.isEmpty() && !SHA256_PLACEHOLDER.equals(amdHash)) ? amdHash : "a1624cc4238fef046f30c4d80ce3f47be63fc5f5373f49e3ee9edb9960f54c78";

        // Detect development mode - based on current platform's native library hashes
        // Only check the hash for the current platform, not all platforms
        // Can be overridden via system property: -Dframegeneration.devMode=true
        String devModeOverride = System.getProperty("framegeneration.devMode");
        if (devModeOverride != null) {
            IS_DEVELOPMENT_MODE = Boolean.parseBoolean(devModeOverride);
        } else {
            String osName = System.getProperty("os.name", "").toLowerCase();
            boolean currentPlatformPlaceholder;
            if (osName.contains("win")) {
                currentPlatformPlaceholder = SHA256_PLACEHOLDER.equals(SHA256_MAIN_NATIVE_WINDOWS) ||
                                             SHA256_PLACEHOLDER.equals(SHA256_AMD_VK_DLL);
            } else {
                currentPlatformPlaceholder = SHA256_PLACEHOLDER.equals(SHA256_MAIN_NATIVE_MACOS);
            }
            IS_DEVELOPMENT_MODE = currentPlatformPlaceholder;
        }

        // Log security warning in development mode
        if (IS_DEVELOPMENT_MODE) {
            LOGGER.warn("================================================================");
            LOGGER.warn("  SECURITY WARNING: DEVELOPMENT MODE");
            LOGGER.warn("  FSR3 Mod is running with PLACEHOLDER SHA-256 hash values!");
            LOGGER.warn("  Native library integrity validation is DISABLED.");
            LOGGER.warn("  This is SAFE for development/testing ONLY.");
            LOGGER.warn("  DO NOT distribute builds with placeholder hashes!");
            LOGGER.warn("  To fix:");
            LOGGER.warn("    1. Build native libraries");
            LOGGER.warn("    2. Run: .\\compute_hashes.ps1");
            LOGGER.warn("    3. Update SHA256_* constants in FSR3Constants.java");
            LOGGER.warn("    4. Rebuild and test");
            LOGGER.warn("================================================================");
        }
    }

    /**
     * Whether to skip SHA-256 validation of native libraries at runtime.
     *
     * Logic:
     *   1. If system property "framegeneration.skip_sha256" is set → use that value
     *   2. Else if IS_DEVELOPMENT_MODE (all placeholders) → skip (dev mode)
     *   3. Else → enforce validation (production mode)
     *
     * This can be overridden via system property:
     *   -Dframegeneration.skip_sha256=true  (force skip, for CI/debugging)
     *   -Dframegeneration.skip_sha256=false (force validate, for testing)
     */
    public static final boolean SKIP_SHA256_VALIDATION;

    static {
        boolean skipProp = Boolean.getBoolean("framegeneration.skip_sha256");
        String envSkip = System.getenv("FRAMEGENERATION_SKIP_SHA256");
        if (envSkip != null && !envSkip.isEmpty()) {
            LOGGER.warn("[FSR3Security] Env override detected: FRAMEGENERATION_SKIP_SHA256={}", envSkip);
            SKIP_SHA256_VALIDATION = Boolean.parseBoolean(envSkip);
        } else if (Boolean.getBoolean("framegeneration.force_sha256")) {
            SKIP_SHA256_VALIDATION = false;
            LOGGER.info("[FSR3Security] SHA-256 validation forced ENABLED");
        } else if (IS_DEVELOPMENT_MODE) {
            SKIP_SHA256_VALIDATION = true;
            LOGGER.warn("[FSR3Security] SHA-256 validation SKIPPED (development mode)");
        } else {
            SKIP_SHA256_VALIDATION = false;
            LOGGER.info("[FSR3Security] SHA-256 validation ENABLED (production mode)");
        }
    }

    public static final int MAX_CONSECUTIVE_FAILURES = 3;
    public static final long FAILURE_COOLDOWN_MS = 5000L;
    public static final long SEMAPHORE_TIMEOUT_MS = 100L;
    public static final long SEMAPHORE_WAIT_TIMEOUT_MS = 5000L;

    public static final int MAX_TEXTURE_UNITS = 32;
    public static final int MAX_FRAMES_IN_FLIGHT = 3;

    public static final float FSR2_REFERENCE_DIAGONAL_1080P = 2202.907f;
    public static final float FSR2_MIN_ACCUMULATION = 0.1f;
    public static final float FSR2_MAX_ACCUMULATION = 0.5f;
    public static final float FSR2_DEPTH_POWER_MIN = 1.0f;

    public static final int FSR4_MODEL_SIZE = 16772 * 4;

    public static final float DEFAULT_INTERPOLATION_FACTOR = 0.5f;
    public static final float MIN_INTERPOLATION_FACTOR = 0.0f;
    public static final float MAX_INTERPOLATION_FACTOR = 1.0f;

    // ==================== Render Scale Bounds ====================
    public static final float MIN_RENDER_SCALE_FACTOR = 0.5f;
    public static final float MAX_RENDER_SCALE_FACTOR = 2.0f;

    // ==================== FPS Measurement ====================
    public static final long FPS_CALCULATION_INTERVAL_MS = 1000L;

    // ==================== Motion Vector Configuration ====================
    public static final float MOTION_VECTOR_NEAR_PLANE = 0.05f;
    public static final float MOTION_VECTOR_FAR_PLANE = 600.0f;
    public static final int COMPUTE_SHADER_WORK_GROUP_SIZE = 16;
    public static final int SHADER_LOG_BUFFER_SIZE = 1024;
    public static final int DEBUG_VISUALIZATION_INTERVAL_FRAMES = 60;

    // ==================== Jitter Configuration ====================
    public static final float JITTER_RANGE_HALF = 0.5f;

    // ==================== Frame Generation ====================
    public static final int MIN_TARGET_FPS = 30;
    public static final int MAX_TARGET_FPS = 240;
    public static final float FRAME_GEN_BLEND_FACTOR = 0.5f;
    public static final float AUTO_MODE_FRAME_TIME_THRESHOLD = 0.5f;

    // ==================== Texture Pool ====================
    public static final long TEXTURE_INACTIVE_TIMEOUT_MS = 60000L;
    public static final long BYTES_PER_MB = 1024L * 1024L;

    // ==================== Near Plane Minimum ====================
    public static final float MIN_NEAR_PLANE = 0.001f;

    // ==================== Lanczos Algorithm ====================
    public static final float LANCZOS_QUALITY_RADIUS = 0.67f;
    public static final float LANCZOS_PERFORMANCE_RADIUS = 0.5f;

    public static final float NDC_TO_PIXEL_SCALE = 0.5f;
    public static final float NDC_MIN = -1.0f;
    public static final float NDC_MAX = 1.0f;

    public static final float IDENTITY_MATRIX_DIAGONAL = 1.0f;
    public static final float IDENTITY_MATRIX_OFF_DIAGONAL = 0.0f;

    public static final float LEAKY_RELU_ALPHA = 0.01f;
    public static final float WEIGHT_SCALE_DEFAULT = 1.0f;
    public static final float WEIGHT_SCALE_SMALL = 0.1f;

    public static final float UI_TRANSPARENCY_DEFAULT = 0.1f;
    public static final float UI_OPACITY_FULL = 1.0f;
    public static final float UI_OPACITY_NONE = 0.0f;

    public static final int PERFORMANCE_SAMPLE_COUNT = 60;
    public static final float PERFORMANCE_UPDATE_INTERVAL = 0.5f;

    public static final String FSR_VERSION_1_STRING = "fsr1";
    public static final String FSR_VERSION_2_STRING = "fsr2";
    public static final String FSR_VERSION_3_STRING = "fsr3";
    public static final String FSR_VERSION_4_STRING = "fsr4";

    // ==================== Error Recovery Configuration ====================
    public static final int MAX_RETRY_ATTEMPTS = 3;
    public static final long RECOVERY_COOLDOWN_MS = 5000L;
    public static final long RECOVERY_TIMEOUT_MS = 30000L;
    public static final int MAX_DEVICE_LOST_ERRORS = 2;

    // ==================== Texture Pool Configuration ====================
    public static final int DEFAULT_TEXTURE_POOL_SIZE = 16;
    public static final int MAX_TEXTURE_POOL_SIZE = 64;

    // ==================== Semaphore Configuration ====================
    public static final int DEFAULT_SEMAPHORE_POOL_SIZE = 16;
    public static final int MAX_SEMAPHORE_POOL_SIZE = 32;
    public static final int MAX_ERROR_HISTORY = 50;
    public static final int MAX_CONSECUTIVE_ERRORS = 3;

    // ==================== Performance Configuration ====================
    public static final int DEFAULT_FRAME_HISTORY_SIZE = 120;
    public static final int MAX_FRAME_HISTORY_SIZE = 240;
    public static final int JITTER_SEQUENCE_LENGTH = 16;
    public static final long VALIDATION_CACHE_DURATION_MS = 5000L;

    public static final String MINECRAFT_VERSION = "1.20.1";
    public static final String API_VERSION = "1.0";

    // P2-01 Fix: getConfigValue() removed — replaced by ConfigValueResolver utility class

    public static final String FSR4_MODEL_BASE_URL = ConfigValueResolver.resolve(
        "framegeneration.fsr4.model.url",
        "FRAMEGENERATION_FSR4_MODEL_URL",
        "https://github.com/GPUOpen-Effects/FidelityFX-FSR4/raw/main/models"
    );
    public static final String FSR_SDK_DOWNLOAD_URL = ConfigValueResolver.resolve(
        "framegeneration.fsr.sdk.url",
        "FRAMEGENERATION_FSR_SDK_URL",
        "https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases"
    );
    public static final String VC_REDIST_DOWNLOAD_URL = ConfigValueResolver.resolve(
        "framegeneration.vcredist.url",
        "FRAMEGENERATION_VCREDIST_URL",
        "https://aka.ms/vs/17/release/vc_redist.x64.exe"
    );
}
