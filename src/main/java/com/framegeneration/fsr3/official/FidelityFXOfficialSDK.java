package com.framegeneration.fsr3.official;

import java.io.File;
import java.nio.file.Path;
import java.util.Collections;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.SelfContainedNativeLoader;

/**
 * @brief FidelityFXOfficialSDK component for framegeneration
 * @details Provides functionality for the FidelityFXOfficialSDK module.
 */
public class FidelityFXOfficialSDK {

    private static final Logger LOGGER = LogManager.getLogger(FidelityFXOfficialSDK.class);
    private static final Set<String> loadedLibraries = Collections.newSetFromMap(new ConcurrentHashMap<>());

    public static final String SDK_VERSION = "2.2.0";
    public static final String FSR_UPSCALER_VERSION = "4.1.0";
    public static final String FSR_FRAMEGEN_VERSION = "4.1.0";

    private static final String LOADER_DLL = FSR3Constants.AMD_FIDELITYFX_LOADER_DLL;
    private static final String UPSCALER_DLL = FSR3Constants.AMD_FIDELITYFX_UPSCALER_DLL;
    private static final String FRAMEGEN_DLL = FSR3Constants.AMD_FIDELITYFX_FRAMEGEN_DLL;
    private static final String DENOISER_DLL = FSR3Constants.AMD_FIDELITYFX_DENOISER_DLL;
    private static final String RADIANCE_DLL = FSR3Constants.AMD_FIDELITYFX_RADIANCE_DLL;

    private static boolean sdkLoaded = false;
    private static boolean upscalerAvailable = false;
    private static boolean frameGenAvailable = false;
    private static boolean denoiserAvailable = false;
    private static boolean radianceAvailable = false;

    public static boolean initialize() {
        if (sdkLoaded) {
            return true;
        }

        try {
            LOGGER.info("==================================================");
            LOGGER.info("   AMD FidelityFX Official SDK {}...", SDK_VERSION);
            LOGGER.info("==================================================");

            if (!loadLibrary(LOADER_DLL)) {
                LOGGER.error("[ERROR] Loader DLL: {}", LOADER_DLL);
                return false;
            }
            LOGGER.info("[OK] Loader DLL loaded");

            upscalerAvailable = loadLibrary(UPSCALER_DLL);
            if (upscalerAvailable) {
                LOGGER.info("[OK] Upscaler (FSR 1/2/3/4)");
            } else {
                LOGGER.warn("[WARN] Upscaler not available");
            }

            frameGenAvailable = loadLibrary(FRAMEGEN_DLL);
            if (frameGenAvailable) {
                LOGGER.info("[OK] FrameGen (FSR 4 FG)");
            } else {
                LOGGER.warn("[WARN] FrameGen not available");
            }

            denoiserAvailable = loadLibrary(DENOISER_DLL);
            if (denoiserAvailable) {
                LOGGER.info("[OK] Denoiser loaded");
            }

            radianceAvailable = loadLibrary(RADIANCE_DLL);
            if (radianceAvailable) {
                LOGGER.info("[OK] Radiance loaded");
            }

            sdkLoaded = true;

            LOGGER.info("==================================================");
            LOGGER.info("  AMD FidelityFX SDK Status");
            LOGGER.info("  Upscaler: {}", upscalerAvailable ? "available" : "unavailable");
            LOGGER.info("  FrameGen: {}", frameGenAvailable ? "available" : "unavailable");
            LOGGER.info("  Denoiser: {}", denoiserAvailable ? "available" : "unavailable");
            LOGGER.info("  Radiance: {}", radianceAvailable ? "available" : "unavailable");
            LOGGER.info("==================================================");

            return true;

        } catch (Exception e) {
            LOGGER.error("❌  FidelityFX SDK : {}", e.getMessage(), e);
            return false;
        }
    }

    private static boolean loadLibrary(String dllName) {
        if (loadedLibraries.contains(dllName)) {
            return true;
        }
        try {
            // SelfContainedNativeLoader.extractAndLoadLibrary() extracts from JAR
            // and calls System.load() internally. We just check the result.
            Path dllPath = SelfContainedNativeLoader.extractAndLoadLibrary(dllName);
            if (dllPath != null) {
                loadedLibraries.add(dllName);
                return true;
            }
            LOGGER.debug("{} : extraction failed", dllName);
            return false;

        } catch (Exception e) {
            LOGGER.debug("{} : {}", dllName, e.getMessage());
            return false;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.debug("{} : {}", dllName, e.getMessage());
            return false;
        }
    }

    public static boolean isLoaded() {
        return sdkLoaded;
    }

    public static boolean isUpscalerAvailable() {
        return upscalerAvailable;
    }

    public static boolean isFrameGenAvailable() {
        return frameGenAvailable;
    }

    public static boolean isDenoiserAvailable() {
        return denoiserAvailable;
    }

    public static boolean isRadianceAvailable() {
        return radianceAvailable;
    }

    public static String getVersionInfo() {
        return String.format(
            "AMD FidelityFX SDK %s (FSR Upscaler %s, FrameGen %s)",
            SDK_VERSION, FSR_UPSCALER_VERSION, FSR_FRAMEGEN_VERSION
        );
    }

    public static String ffxGetVersion() {
        try {
            return SDK_VERSION;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("ffxGetVersion : {}", e.getMessage());
            return SDK_VERSION;
        }
    }

    static {
        initialize();
    }
}
