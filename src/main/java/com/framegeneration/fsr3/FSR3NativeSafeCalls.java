package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import org.jetbrains.annotations.NotNull;
import org.jetbrains.annotations.Nullable;

final class FSR3NativeSafeCalls {
    private static final AtomicBoolean libraryLoadChecked = new AtomicBoolean(false);

    private FSR3NativeSafeCalls() {
    }

    static boolean checkNativeLibraryLoaded() {
        if (libraryLoadChecked.get()) {
            return FSR3Native.isNativeLibraryLoaded();
        }
        synchronized (FSR3Native.class) {
            if (libraryLoadChecked.get()) {
                return FSR3Native.isNativeLibraryLoaded();
            }
            try {
                boolean loaded = FSR3Native.isNativeLibraryLoaded();
                libraryLoadChecked.set(true);
                if (loaded) {
                    FSR3Logger.info("[FSR3Native] Native library verified as loaded");
                } else {
                    FSR3Logger.warn("[FSR3Native] Native library not loaded");
                }
                return loaded;
            } catch (Exception e) {
                FSR3Logger.error("[FSR3Native] Error checking native library: {}", e.getMessage());
                libraryLoadChecked.set(true);
                return false;
            }
        }
    }

    static boolean[] getSupportedVersions() {
        try {
            boolean fsr1 = true;
            boolean fsr2 = FSR3Native.Safe.isUpscaleSupported();
            boolean fsr3 = FSR3Native.Safe.isFrameGenerationSupported();
            boolean fsr4 = FSR3Native.Safe.isFSR4Supported();
            FSR3Logger.debug("[FSR3Native] Versions - FSR1: {}, FSR2: {}, FSR3: {}, FSR4: {}", fsr1, fsr2, fsr3, fsr4);
            return new boolean[]{fsr1, fsr2, fsr3, fsr4};
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[FSR3Native] Native library not available for version check: {}", e.getMessage());
            return new boolean[]{true, false, false, false};
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error checking versions: {}", e.getMessage());
            return new boolean[]{true, false, false, false};
        }
    }

    static String getSafeVersion() {
        try {
            String version = FSR3Native.getVersion();
            if (version != null && !version.isEmpty()) {
                return version;
            }
            FSR3Logger.warn("[FSR3Native] Version returned empty");
            return "Unknown";
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting version: {}", e.getMessage());
            return "Unknown";
        }
    }

    @Nullable
    static String getLastErrorSafe() {
        try {
            return FSR3Native.getLastError();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting last error: {}", e.getMessage());
            return null;
        }
    }

    @NotNull
    static float[] getStatsSafe(long contextHandle) {
        try {
            float[] stats = FSR3Native.getStats(contextHandle);
            return stats != null ? stats : new float[0];
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting stats: {}", e.getMessage());
            return new float[0];
        }
    }

    @NotNull
    static float[] getStatsSafe() {
        try {
            float[] stats = FSR3Native.getStats();
            return stats != null ? stats : new float[0];
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting stats: {}", e.getMessage());
            return new float[0];
        }
    }

    @NotNull
    static float[] getJitterOffsetSafe(long contextHandle, int frameIndex) {
        try {
            float[] outXY = new float[2];
            if (FSR3Native.getJitterOffset(contextHandle, frameIndex, outXY)) {
                return outXY;
            }
            return new float[]{0.0f, 0.0f};
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting jitter offset: {}", e.getMessage());
            return new float[]{0.0f, 0.0f};
        }
    }

    static boolean getSafeFSR4Available() {
        try {
            return FSR3Native.isFSR4Supported();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error checking FSR4: {}", e.getMessage());
            return false;
        }
    }

    static boolean getSafeFSR3Supported() {
        try {
            return FSR3Native.isFrameGenerationSupported() || FSR3Native.isUpscaleSupported();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error checking FSR3: {}", e.getMessage());
            return false;
        }
    }
}
