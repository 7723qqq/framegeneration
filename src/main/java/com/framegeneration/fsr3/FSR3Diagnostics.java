package com.framegeneration.fsr3;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.DegradationLevel;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.DiagnosticInfo;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.ErrorType;
import com.framegeneration.fsr3.coordinator.FSR3RenderCoordinator.InitStage;

/**
 * FSR3 Diagnostic Command Handler
 *
 * Provides command-line diagnostic interface, invocable via in-game chat or external commands
 *
 * Usage:
 *   FSR3Diagnostics.run();           // Full diagnostics
 *   FSR3Diagnostics.summary();        // Short summary
 *   FSR3Diagnostics.test();            // Run diagnostic tests
 *   FSR3Diagnostics.export();          // Export diagnostic info
 */
public class FSR3Diagnostics {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Diagnostics");

    private FSR3Diagnostics() {}

    /**
     * Run full diagnostics
     */
    public static void run() {
        LOGGER.info("=".repeat(60));
        LOGGER.info("FSR3 Frame Generation - Full Diagnostics");
        LOGGER.info("=".repeat(60));

        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        DiagnosticInfo info = coordinator.getDiagnosticInfo();

        // 1. Initialization status
        LOGGER.info("--- Initialization Status ---");
        LOGGER.info("  Stage: {}", info.stage);
        LOGGER.info("  Init Attempts: {}", info.initAttempts);
        LOGGER.info("  Uptime: {}ms", info.uptimeMs);

        // 2. Degradation status
        LOGGER.info("\n--- Degradation Status ---");
        LOGGER.info("  Level: {}", info.degradationLevel);
        LOGGER.info("  Zero Copy: {}", info.zeroCopyEnabled);
        LOGGER.info("  Frame Generation: {}", info.frameGenerationEnabled);

        // 3. Error status
        LOGGER.info("\n--- Error Status ---");
        if (info.lastErrorType != null) {
            LOGGER.info("  Last Error Type: {}", info.lastErrorType);
            LOGGER.info("  Last Error Message: {}", info.lastErrorMessage);
        } else {
            LOGGER.info("  No errors recorded");
        }

        // 4. Frame statistics
        LOGGER.info("\n--- Frame Statistics ---");
        LOGGER.info("  Total Frames: {}", info.totalFrames);
        LOGGER.info("  Successful Frames: {}", info.successfulFrames);
        LOGGER.info("  Failed Frames: {}", info.failedFrames);
        LOGGER.info("  Success Rate: {}%", String.format("%.1f", info.getSuccessRate()));
        LOGGER.info("  Time Since Last Frame: {}ms", info.timeSinceLastFrame);

        // 5. Resolution info
        LOGGER.info("\n--- Resolution Info ---");
        LOGGER.info("  Render Resolution: {}x{}", info.renderWidth, info.renderHeight);
        LOGGER.info("  Display Resolution: {}x{}", info.displayWidth, info.displayHeight);
        if (info.renderWidth > 0 && info.displayWidth > 0) {
            float ratio = (float) info.renderWidth / info.displayWidth;
            LOGGER.info("  Render Scale: {}x ({}%)", String.format("%.2f", ratio), String.format("%.0f", ratio * 100));
        }

        // 6. Feature tests
        LOGGER.info("\n--- Feature Tests ---");
        testNativeAvailability();
        testGPUProfile();
        testRendererState();
        testNativeMethods();

        LOGGER.info("=".repeat(60));
    }

    /**
     * Short summary
     */
    public static void summary() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        DiagnosticInfo info = coordinator.getDiagnosticInfo();

        StringBuilder sb = new StringBuilder();
        sb.append("[FSR3] ");

        // Status
        switch (info.stage) {
            case READY:
                sb.append("READY");
                break;
            case FAILED:
                sb.append("FAILED");
                break;
            case NOT_STARTED:
                sb.append("NOT_INITIALIZED");
                break;
            default:
                sb.append("INITIALIZING(").append(info.stage).append(")");
                break;
        }

        // Degradation
        if (info.degradationLevel != DegradationLevel.NONE) {
            sb.append(" [").append(info.degradationLevel).append("]");
        }

        // Error
        if (info.lastErrorType != null) {
            sb.append(" [ERR:").append(info.lastErrorType.name()).append("]");
        }

        // Performance
        if (info.totalFrames > 0) {
            sb.append(String.format(" %.1f%%", info.getSuccessRate()));
        }

        // Resolution
        if (info.displayWidth > 0 && info.displayHeight > 0) {
            sb.append(String.format(" %dx%d", info.displayWidth, info.displayHeight));
        }

        LOGGER.info(sb.toString());
    }

    /**
     * Run diagnostic tests
     */
    public static boolean test() {
        LOGGER.info("Running FSR3 diagnostics tests...");

        boolean allPassed = true;

        // Test 1: Native library
        LOGGER.info("\n[Test 1] Native Library");
        if (SelfContainedNativeLoader.isNativeLoaded()) {
            LOGGER.info("  PASS: Native library loaded");
        } else {
            LOGGER.warn("  FAIL: Native library not loaded");
            allPassed = false;
        }

        // Test 2: Configuration
        LOGGER.info("\n[Test 2] Configuration");
        LOGGER.info("  FSR3 Enabled: {}", FSR3Config.isEnabled());
        LOGGER.info("  Render Scale: {}", FSR3Config.getRenderScale());
        LOGGER.info("  Frame Generation: {}", FSR3Config.isFrameGenerationEnabled());

        // Test 3: Coordinator state
        LOGGER.info("\n[Test 3] Coordinator State");
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        DiagnosticInfo info = coordinator.getDiagnosticInfo();
        LOGGER.info("  Stage: {}", info.stage);
        LOGGER.info("  Is Ready: {}", info.stage == InitStage.READY);
        LOGGER.info("  Is Healthy: {}", coordinator.isHealthy());

        // Test 4: Renderer state
        LOGGER.info("\n[Test 4] Renderer State");
        try {
            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            LOGGER.info("  FSRRenderer Initialized: {}", renderer.isInitialized());
        } catch (Exception e) {
            LOGGER.error("  FAIL: FSRRenderer check failed: {}", e.getMessage());
            allPassed = false;
        }

        try {
            OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
            LOGGER.info("  OptimizedGLVulkanFSR Initialized: {}", optimizedFSR.isInitialized());
            LOGGER.info("  Zero Copy Enabled: {}", optimizedFSR.isZeroCopyEnabled());
        } catch (Exception e) {
            LOGGER.error("  FAIL: OptimizedGLVulkanFSR check failed: {}", e.getMessage());
            allPassed = false;
        }

        try {
            FSR3Manager manager = FSR3Manager.getInstance();
            LOGGER.info("  FSR3Manager Initialized: {}", manager.isInitialized());
        } catch (Exception e) {
            LOGGER.error("  FAIL: FSR3Manager check failed: {}", e.getMessage());
            allPassed = false;
        }

        // Test 5: Native methods
        LOGGER.info("\n[Test 5] Native Methods");
        testNativeMethods();

        LOGGER.info("\n" + "=".repeat(40));
        if (allPassed) {
            LOGGER.info("All tests PASSED");
        } else {
            LOGGER.warn("Some tests FAILED - see above for details");
        }
        LOGGER.info("=".repeat(40));

        return allPassed;
    }

    /**
     * Test Native library availability
     */
    private static void testNativeAvailability() {
        LOGGER.info("  Native Library: {}",
            SelfContainedNativeLoader.isNativeLoaded() ? "LOADED" : "NOT_LOADED");

        if (!SelfContainedNativeLoader.isNativeLoaded()) {
            String[] possibleReasons = {
                "Native library file not found",
                "Failed to extract native library",
                "Incompatible native library version",
                "Native library loading disabled in config"
            };
            for (String reason : possibleReasons) {
                LOGGER.info("    Possible reason: {}", reason);
            }
        }
    }

    /**
     * Test GPU Profile
     */
    private static void testGPUProfile() {
        try {
            boolean gpuProfileReady = false;
            try {
                com.framegeneration.hud.FSR3PerformanceHUD hud = com.framegeneration.hud.FSR3PerformanceHUD.getInstance();
                gpuProfileReady = hud != null && hud.isEnabled();
            } catch (Exception e) {
                gpuProfileReady = false;
            }
            LOGGER.info("  GPU Profile: {}",
                gpuProfileReady ? "READY" : "NOT_READY");
        } catch (Exception e) {
            LOGGER.warn("  GPU Profile check failed: {}", e.getMessage());
        }
    }

    /**
     * Test renderer state
     */
    private static void testRendererState() {
        try {
            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            LOGGER.info("  FSRRenderer: {}",
                renderer.isInitialized() ? "INITIALIZED" : "NOT_INITIALIZED");
        } catch (Exception e) {
            LOGGER.warn("  FSRRenderer check failed: {}", e.getMessage());
        }

        try {
            OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
            LOGGER.info("  OptimizedGLVulkanFSR: {}",
                optimizedFSR.isInitialized() ? "INITIALIZED" : "NOT_INITIALIZED");
            LOGGER.info("    Zero Copy: {}",
                optimizedFSR.isZeroCopyEnabled() ? "ENABLED" : "DISABLED");
        } catch (Exception e) {
            LOGGER.warn("  OptimizedGLVulkanFSR check failed: {}", e.getMessage());
        }
    }

    /**
     * Test Native methods
     */
    private static void testNativeMethods() {
        try {
            // Test basic native call
            FSR3Native.getWindowHandle();
            LOGGER.info("  FSR3Native.getWindowHandle: OK");
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("  FSR3Native.getWindowHandle: FAIL - {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.warn("  FSR3Native.getWindowHandle: FAIL - {}", e.getMessage());
        }

        try {
            FSR3Native.resetHistory();
            LOGGER.info("  FSR3Native.resetHistory: OK");
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("  FSR3Native.resetHistory: FAIL - {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.warn("  FSR3Native.resetHistory: FAIL - {}", e.getMessage());
        }
    }

    /**
     * Export diagnostic information (for log files)
     */
    public static String export() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        DiagnosticInfo info = coordinator.getDiagnosticInfo();

        StringBuilder sb = new StringBuilder();
        sb.append("=== FSR3 Diagnostics Export ===\n");
        sb.append("Timestamp: ").append(System.currentTimeMillis()).append("\n\n");

        sb.append("--- System Info ---\n");
        sb.append("  Mod Version: ").append(FSR3Constants.MOD_VERSION).append("\n");
        sb.append("  Minecraft Version: ").append(FSR3Constants.MINECRAFT_VERSION).append("\n");
        sb.append("  API Version: ").append(FSR3Constants.API_VERSION).append("\n\n");

        sb.append("--- State ---\n");
        sb.append("  Stage: ").append(info.stage).append("\n");
        sb.append("  Degradation: ").append(info.degradationLevel).append("\n");
        sb.append("  Error: ");
        if (info.lastErrorType != null) {
            sb.append(info.lastErrorType.name());
            if (info.lastErrorMessage != null) {
                sb.append(" - ").append(info.lastErrorMessage);
            }
        } else {
            sb.append("none");
        }
        sb.append("\n\n");

        sb.append("--- Performance ---\n");
        sb.append("  Total Frames: ").append(info.totalFrames).append("\n");
        sb.append("  Success Rate: ").append(String.format("%.2f%%", info.getSuccessRate())).append("\n");
        sb.append("  Uptime: ").append(info.uptimeMs).append("ms\n\n");

        sb.append("--- Resolution ---\n");
        sb.append("  Render: ").append(info.renderWidth).append("x").append(info.renderHeight).append("\n");
        sb.append("  Display: ").append(info.displayWidth).append("x").append(info.displayHeight).append("\n\n");

        sb.append("--- Configuration ---\n");
        sb.append("  FSR3 Enabled: ").append(FSR3Config.isEnabled()).append("\n");
        sb.append("  Frame Gen Enabled: ").append(FSR3Config.isFrameGenerationEnabled()).append("\n");
        sb.append("  Render Scale: ").append(FSR3Config.getRenderScale()).append("\n\n");

        sb.append("=== End of Diagnostics ===\n");

        return sb.toString();
    }

    /**
     * Log startup banner
     */
    public static void logStartupBanner() {
        LOGGER.info("--- FSR3 Frame Generation ---");
        LOGGER.info("  ██████╗ ███████╗ █████╗ ██████╗ ");
        LOGGER.info("  ██╔══██╗██╔════╝██╔══██╗██╔══██╗");
        LOGGER.info("  ██║  ██║█████╗  ███████║██║  ██║");
        LOGGER.info("  ██║  ██║██╔══╝  ██╔══██║██║  ██║");
        LOGGER.info("  ██████╔╝███████╗██║  ██║██████╔╝");
        LOGGER.info("  ╚═════╝ ╚══════╝╚═╝  ╚═╝╚═════╝ ");
        LOGGER.info("---");
        LOGGER.info("  AMD FidelityFX Super Resolution 3 (FSR3)");
        LOGGER.info("  Frame Generation Mod for Minecraft");
        LOGGER.info("--- Version Info ---");
        LOGGER.info("  Version: {}", FSR3Constants.MOD_VERSION);
        LOGGER.info("  Minecraft: {}", FSR3Constants.MINECRAFT_VERSION);
        LOGGER.info("  API: {}", FSR3Constants.API_VERSION);
        LOGGER.info("--- Runtime Status ---");
        LOGGER.info("  Native Library: {}",
            SelfContainedNativeLoader.isNativeLoaded() ? "LOADED" : "NOT_LOADED");
        LOGGER.info("  FSR3 Enabled: {}", FSR3Config.isEnabled());
        LOGGER.info("  Frame Gen: {}", FSR3Config.isFrameGenerationEnabled());
        LOGGER.info("  Render Scale: {}", FSR3Config.getRenderScale());
        LOGGER.info("--- End Startup Banner ---");
    }

    /**
     * Log shutdown banner
     */
    public static void logShutdownBanner() {
        FSR3RenderCoordinator coordinator = FSR3RenderCoordinator.getInstance();
        DiagnosticInfo info = coordinator.getDiagnosticInfo();

        LOGGER.info("--- FSR3 Shutdown ---");
        LOGGER.info("  Shutting down FSR3 Frame Generation...");
        LOGGER.info("---");
        LOGGER.info("  Session Statistics:");
        LOGGER.info("    Total Frames: {}", info.totalFrames);
        LOGGER.info("    Success Rate: {}%", String.format("%.1f", info.getSuccessRate()));
        LOGGER.info("    Uptime: {}ms", info.uptimeMs);
        LOGGER.info("---");
        LOGGER.info("  Thank you for using FSR3!");
        LOGGER.info("--- End Shutdown Banner ---");
    }
}
