package com.framegeneration;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.command.FSR3Commands;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3FileIntegrityChecker;
import com.framegeneration.fsr3.FSR3FileIntegrityChecker.IntegrityReport;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.gpu.GPUProfileCommands;
import com.framegeneration.gpu.GPUProfileManager;
import com.framegeneration.input.FSR3HotkeyManager;
import com.framegeneration.util.ShaderResourceExtractor;
import net.minecraftforge.client.event.RegisterKeyMappingsEvent;
import net.minecraftforge.common.MinecraftForge;
import net.minecraftforge.event.RegisterCommandsEvent;
import net.minecraftforge.event.TickEvent;
import net.minecraftforge.event.entity.EntityTeleportEvent;
import net.minecraftforge.event.entity.player.PlayerEvent;
import net.minecraftforge.eventbus.api.IEventBus;
import net.minecraftforge.eventbus.api.SubscribeEvent;
import net.minecraftforge.fml.ModLoadingContext;
import net.minecraftforge.fml.common.Mod;
import net.minecraftforge.fml.event.lifecycle.FMLClientSetupEvent;
import net.minecraftforge.fml.event.lifecycle.FMLCommonSetupEvent;
import net.minecraftforge.fml.event.lifecycle.FMLLoadCompleteEvent;
import net.minecraftforge.fml.javafmlmod.FMLJavaModLoadingContext;
import com.mojang.blaze3d.systems.RenderSystem;
import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Main entry point for the FSR3 Frame Generation mod.
 *
 * <p>Registers lifecycle event listeners for common setup, client setup, and load completion.
 * Handles native library initialization, file integrity checks, command registration,
 * GPU profile manager lazy initialization on the render thread, and graceful shutdown cleanup.</p>
 *
 * @since 1.0.0
 * @author FrameGeneration Team
 */
// Suppresses deprecation warnings for FMLJavaModLoadingContext.getModEventBus() which is
// deprecated in newer Forge but required for 1.20.1 compatibility. Migration to the new
// event bus API will be done when upgrading to a newer Minecraft/Forge version.
@SuppressWarnings("deprecation")
@Mod(FSR3Constants.MOD_ID)
public class FSR3Mod {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID);
    private static volatile boolean gpuInitialized = false;
    private static volatile boolean gpuInitFailed = false;
    private static final int MAX_INIT_RETRIES = 10;
    // Thread constraint: only accessed on the client tick event thread (main render loop).
    // No synchronization needed as long as all reads/writes remain in onClientTick().
    private static int initRetryCount = 0;
    private static final AtomicBoolean shutdownRequested = new AtomicBoolean(false);
    private static final AtomicBoolean renderThreadCleanupComplete = new AtomicBoolean(false);

    public FSR3Mod() {
        IEventBus modEventBus = FMLJavaModLoadingContext.get().getModEventBus();
        modEventBus.addListener(this::onCommonSetup);
        modEventBus.addListener(this::onClientSetup);
        modEventBus.addListener(this::onLoadComplete);
        modEventBus.addListener(this::onRegisterKeyMappings);

        Runtime.getRuntime().addShutdownHook(new Thread(this::onShutdown));

        MinecraftForge.EVENT_BUS.register(this);
    }

    private void onCommonSetup(final FMLCommonSetupEvent event) {
        LOGGER.info("FSR3 Mod common setup");
        FSR3Config.register(ModLoadingContext.get());

        event.enqueueWork(() -> {
            performFileIntegrityCheck();
        });
    }

    private void performFileIntegrityCheck() {
        LOGGER.info("[FSR3] Starting file integrity check...");
        long startTime = System.currentTimeMillis();

        try {
            FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
            IntegrityReport report = checker.performFullCheck();

            long duration = System.currentTimeMillis() - startTime;
            LOGGER.info("[FSR3] File integrity check completed, duration: {}ms", duration);

            if (report.hasCriticalIssues()) {
                LOGGER.error("========================================");
                LOGGER.error("[FSR3] Critical file missing detected!");
                LOGGER.error("========================================");

                for (FSR3FileIntegrityChecker.FileCheckResult result : report.getCriticalMissingFiles()) {
                    LOGGER.error("  [X] Missing: {}", result.getResourceName());
                    LOGGER.error("     Path: {}", result.getFilePath());
                    if (result.getErrorMessage() != null) {
                        LOGGER.error("     Description: {}", result.getErrorMessage());
                    }
                }

                LOGGER.error("========================================");
                LOGGER.error("Mod may not function properly, please verify mod files are complete");
            } else {
                LOGGER.info("[FSR3] File integrity check passed");
                LOGGER.info("   Files checked: {} files", report.getTotalChecked());
                LOGGER.info("   Missing files: {} files", report.getTotalMissing());
                // P0-01 Fix: Guard against divide-by-zero when getTotalChecked() returns 0
                int totalChecked = report.getTotalChecked();
                if (totalChecked > 0) {
                    double integrityRate = (1.0 - (double) report.getTotalMissing() / totalChecked) * 100;
                    LOGGER.info("   Integrity rate: {}%", String.format("%.1f", integrityRate));
                } else {
                    LOGGER.info("   Integrity rate: N/A (no files checked)");
                }
            }

            if (report.getTotalMissing() > 0 && !report.hasCriticalIssues()) {
                LOGGER.warn("[FSR3] Non-critical files missing, some features may be limited:");
                for (FSR3FileIntegrityChecker.FileCheckResult result : report.getMissingFiles()) {
                    if (result.getSeverity() != FSR3FileIntegrityChecker.Severity.CRITICAL) {
                        LOGGER.warn("  - {} [{}]", result.getResourceName(), result.getSeverity().getDisplayName());
                    }
                }
            }

        } catch (Exception e) {
            LOGGER.error("[FSR3] File integrity check exception: {}", e.getMessage(), e);
        }
    }

    private void onClientSetup(final FMLClientSetupEvent event) {
        LOGGER.info("FSR3 Mod client setup");

        FSR3HotkeyManager.initializeDefaultCallbacks();

        if (FSR3Native.isNativeLibraryLoaded()) {
            FSR3Manager.setNativeLibraryLoaded(true);
            LOGGER.info("FSR3 Native library loaded successfully");
            LOGGER.info("Backend: {}", FSR3Native.getBackendName());

            String shaderPath = ShaderResourceExtractor.extractAndSetShaderPath();
            if (shaderPath == null) {
                FSR3Manager.setNativeLibraryLoaded(false);
                LOGGER.error("FSR disabled because the required SPIR-V resource set is incomplete");
                return;
            }

        } else {
            FSR3Manager.setNativeLibraryLoaded(false);
            LOGGER.error("========================================");
            LOGGER.error("FSR3 Native library failed to load!");
            LOGGER.error("========================================");
            LOGGER.error("Possible causes:");
            LOGGER.error("  1. Missing native library files");
            LOGGER.error("  2. Incompatible architecture (expected: {})", System.getProperty("os.arch"));
            LOGGER.error("  3. Missing Visual C++ Redistributable");
            LOGGER.error("  4. Corrupted mod installation");
            LOGGER.error("========================================");
            LOGGER.error("Please verify mod files are complete and properly installed.");
            LOGGER.error("FSR3 features will be disabled.");
        }
    }

    private void onLoadComplete(final FMLLoadCompleteEvent event) {
        LOGGER.info("FSR3 Mod load complete");
        if (FSR3Native.isNativeLibraryLoaded()) {
            LOGGER.info("FSR3 Version: {}", FSR3Native.getFSR3Version());
        } else {
            LOGGER.warn("FSR3 Native library not loaded, skipping version check");
        }
    }

    private void onRegisterKeyMappings(final RegisterKeyMappingsEvent event) {
        LOGGER.info("Registering FSR3 key mappings");
        FSR3HotkeyManager.registerKeyMappings(event);
    }

    private void onShutdown() {
        shutdownRequested.set(true);
        LOGGER.info("FSR3 Mod JVM shutdown signaled; GL/native cleanup is deferred to the render-thread close path");
    }

    public static boolean isShutdownRequested() {
        return shutdownRequested.get();
    }

    public static void cleanupOnRenderThread() {
        if (!RenderSystem.isOnRenderThread()) {
            throw new IllegalStateException("FSR3 cleanup requires the render thread");
        }
        if (!renderThreadCleanupComplete.compareAndSet(false, true)) {
            return;
        }
        cleanup();
    }

    @SubscribeEvent
    public void onClientTick(TickEvent.ClientTickEvent event) {
        if (event.phase == TickEvent.Phase.START) {
            if (!gpuInitialized && !gpuInitFailed) {
                try {
                    GPUProfileManager.getInstance().initializeOnRenderThread();
                    gpuInitialized = true;
                    initRetryCount = 0;
                    LOGGER.info("GPU Profile Manager initialized on render thread");
                } catch (Exception e) {
                    LOGGER.error("Failed to initialize GPU Profile Manager: {}", e.getMessage(), e);
                    initRetryCount++;
                    if (initRetryCount >= MAX_INIT_RETRIES) {
                        LOGGER.error("Maximum initialization retries ({}) reached. GPU Profile Manager disabled.", MAX_INIT_RETRIES);
                        gpuInitFailed = true;
                    } else {
                        LOGGER.warn("GPU Profile Manager initialization failed, will retry (attempt {}/{})", initRetryCount, MAX_INIT_RETRIES);
                    }
                }
            }

            try {
                FSR3HotkeyManager.tick();
            } catch (Exception e) {
                LOGGER.error("Failed to tick FSR3HotkeyManager: {}", e.getMessage(), e);
            }
        }
    }

    @SubscribeEvent
    public void onChangedDimension(PlayerEvent.PlayerChangedDimensionEvent event) {
        if (event.getEntity() == net.minecraft.client.Minecraft.getInstance().player) {
            FSR3CameraJitter.requestHistoryReset();
        }
    }

    @SubscribeEvent
    public void onRespawn(PlayerEvent.PlayerRespawnEvent event) {
        if (event.getEntity() == net.minecraft.client.Minecraft.getInstance().player) {
            FSR3CameraJitter.requestHistoryReset();
        }
    }

    @SubscribeEvent
    public void onTeleport(EntityTeleportEvent event) {
        if (event.getEntity() == net.minecraft.client.Minecraft.getInstance().player) {
            FSR3CameraJitter.requestHistoryReset();
        }
    }

    @SubscribeEvent
    public void onRegisterCommands(RegisterCommandsEvent event) {
        LOGGER.info("Registering FSR3 commands");
        FSR3Commands.register(event.getDispatcher());
        GPUProfileCommands.register(event.getDispatcher());
    }

    private static void cleanup() {
        if (gpuInitialized) {
            try {
                GPUProfileManager.getInstance().cleanup();
                LOGGER.info("GPU Profile Manager cleanup completed");
            } catch (Exception e) {
                LOGGER.error("Failed to cleanup GPU Profile Manager: {}", e.getMessage(), e);
            }
            gpuInitialized = false;
        }
        try {
            FSR3Native.shutdownAll();
            LOGGER.info("FSR3 Native cleanup completed");
        } catch (Exception e) {
            LOGGER.error("Failed to cleanup FSR3 Native: {}", e.getMessage(), e);
        }
    }
}
