package com.framegeneration.fsr3;

import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.fsr3.context.FSR3ContextManager;
import com.framegeneration.fsr3.debug.DebugVisualization;
import com.framegeneration.fsr3.framegen.FrameGenerator;
import com.framegeneration.fsr3.fsr4.FSR4Pipeline;
import com.framegeneration.fsr3.ui.UICompositor;
import com.framegeneration.fsr3.upscale.UpscaleManager;

final class FSR3NativeShutdown {
    private FSR3NativeShutdown() {
    }

    static void shutdownAll() {
        FSR3Logger.info("[FSR3Native] Shutting down all subsystems...");
        Runnable[] shutdownSteps = {
            com.framegeneration.hud.FSR3PerformanceHUD::shutdownInstance,
            FrameGenerator::cleanup,
            UICompositor::cleanup,
            FSR4Pipeline::cleanup,
            FSR4Pipeline::cleanupSystem,
            UpscaleManager::cleanupHistorySystem,
            UpscaleManager::cleanupReactiveMask,
            FSR3Native.DepthFacade::cleanup,
            DebugVisualization::cleanup,
            () -> FSR3ResourceManager.getInstance().cleanup(),
            () -> FSR3GLVulkanInterop.getInstance().cleanup(),
            FSR3ContextManager::shutdown,
            FSR3ContextManager::destroyContext,
            FSR3Native::nativeCleanupSwapChain,
            VulkanBackend::shutdown
        };
        Throwable failure = null;
        for (int i = 0; i < shutdownSteps.length; i++) {
            try {
                shutdownSteps[i].run();
            } catch (Throwable t) {
                FSR3Logger.error("[FSR3Native] Shutdown step {} failed: {}", i, t.getMessage(), t);
                if (failure == null) {
                    failure = t;
                } else {
                    failure.addSuppressed(t);
                }
            }
        }
        if (failure == null) {
            FSR3Logger.info("[FSR3Native] All subsystems shutdown complete");
        } else {
            throw new RuntimeException("[FSR3Native] Shutdown completed with failures", failure);
        }
    }
}
