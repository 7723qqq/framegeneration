package com.framegeneration.fsr3;

import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import net.minecraft.core.BlockPos;

/**
 * @brief FSR3DataCollector component for framegeneration
 * @details Provides functionality for the FSR3DataCollector module.
 */
public class FSR3DataCollector {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/DataCollector");

    private static volatile FSR3DataCollector instance;
    private static final Object LOCK = new Object();

    private final Map<BlockPos, TransparentBlockInfo> transparentBlocks = new ConcurrentHashMap<>();

    private volatile boolean isCollecting = false;
    private volatile int currentFrameId = 0;

    private volatile int totalFrames = 0;
    private volatile int transparentBlockCount = 0;

    public static FSR3DataCollector getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3DataCollector();
                }
            }
        }
        return instance;
    }

    private FSR3DataCollector() {
    }

    public void beginFrame() {
        if (isCollecting) {
            return;
        }

        isCollecting = true;
        transparentBlocks.clear();
        currentFrameId++;

        if (currentFrameId % 60 == 0) {
            LOGGER.debug(": frameId={}", currentFrameId);
        }
    }

    public void endFrame() {
        if (!isCollecting) {
            return;
        }

        transparentBlockCount = transparentBlocks.size();
        isCollecting = false;
        totalFrames++;

        if (currentFrameId % 60 == 0) {
            LOGGER.debug(": ={}", transparentBlockCount);
        }
    }

    public void collectTransparentBlocks() {
        if (!isCollecting) {
            LOGGER.warn("collectTransparentBlocks called but not collecting, call beginFrame() first");
            return;
        }

        if (!transparentBlocks.isEmpty()) {
            LOGGER.debug("Clearing {} stale transparent blocks from previous frame", transparentBlocks.size());
            transparentBlocks.clear();
        }

        if (currentFrameId % 120 == 0) {
            LOGGER.debug("Collecting transparent blocks for frame {}", currentFrameId);
        }
    }

    public void registerTransparentBlock(BlockPos pos, String blockName, float alpha) {
        if (!isCollecting || pos == null) {
            return;
        }

        transparentBlocks.put(pos, new TransparentBlockInfo(blockName, alpha));
    }

    public int getTransparentBlockCount() {
        return transparentBlockCount;
    }

    public int getCurrentFrameId() {
        return currentFrameId;
    }

    public boolean isCollecting() {
        return isCollecting;
    }

    public int getTotalFrames() {
        return totalFrames;
    }

    public void clear() {
        transparentBlocks.clear();
        isCollecting = false;
        currentFrameId = 0;
        totalFrames = 0;
        transparentBlockCount = 0;
    }

    // Retained for future diagnostic/debugging features that will read block name and alpha values.
    @SuppressWarnings("unused")
    private static class TransparentBlockInfo {
        final String blockName;
        final float alpha;

        TransparentBlockInfo(String blockName, float alpha) {
            this.blockName = blockName;
            this.alpha = alpha;
        }
    }
}
