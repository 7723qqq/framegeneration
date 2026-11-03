package com.framegeneration.fsr;

/**
 * JNI bridge to the FSR native rendering library.
 *
 * <p>Provides Java-side access to native FSR 1/2/3/4 upscaling and frame generation
 * capabilities. Manages the lifecycle of the native library, including initialization,
 * version switching, quality configuration, frame processing, and resource cleanup.</p>
 *
 * <p>Implements {@link AutoCloseable} to support try-with-resources usage. Texture handles
 * are validated before being passed to native code to prevent null-pointer dereferences.</p>
 *
 * @since 1.0.0
 * @author FrameGeneration Team
 */
public class FSRNative implements AutoCloseable {

    private static volatile boolean libraryLoaded = false;
    private static volatile UnsatisfiedLinkError loadError = null;

    static {
        try {
            java.nio.file.Path dllPath = com.framegeneration.fsr3.SelfContainedNativeLoader.extractAndLoadLibrary(
                com.framegeneration.config.FSR3Constants.FSR_NATIVE_DLL);
            libraryLoaded = (dllPath != null);
        } catch (UnsatisfiedLinkError e) {
            loadError = e;
            libraryLoaded = false;
        }
    }

    /**
     * Check if the native library was loaded successfully.
     */
    public static boolean isLibraryLoaded() {
        return libraryLoaded;
    }

    /**
     * Get the error that occurred during library loading, or null if loaded successfully.
     */
    public static UnsatisfiedLinkError getLoadError() {
        return loadError;
    }

    /**
     * Validate that a texture handle is non-zero. Throws IllegalArgumentException if invalid.
     */
    private static void validateTextureHandle(long handle, String name) {
        if (handle == 0) {
            throw new IllegalArgumentException(name + " handle must not be 0 (null texture passed to native)");
        }
    }

    public static final int VERSION_AUTO = 0;
    public static final int VERSION_FSR1 = 1;
    public static final int VERSION_FSR2 = 2;
    public static final int VERSION_FSR3 = 3;
    public static final int VERSION_FSR4 = 4;

    public static final int QUALITY_NATIVE = 0;
    public static final int QUALITY_QUALITY = 1;
    public static final int QUALITY_BALANCED = 2;
    public static final int QUALITY_PERFORMANCE = 3;
    public static final int QUALITY_ULTRA_PERFORMANCE = 4;

    public static final int REACTIVE_NONE = 0;
    public static final int REACTIVE_TRANSPARENCY = 1;
    public static final int REACTIVE_BRIGHT = 2;
    public static final int REACTIVE_MOTION = 3;
    public static final int REACTIVE_COMBINED = 4;

    private long managerHandle = 0;
    private volatile boolean initialized = false;

    public native boolean initialize(String configPath);

    public native void destroy();

    public native boolean createManager(int preferredVersion, int qualityMode);

    public native void destroyManager();

    public native int initializeVersion(
        int renderWidth, int renderHeight,
        int outputWidth, int outputHeight,
        float sharpness
    );

    public native int switchVersion(int newVersion);

    public native int generateFrame(
        long colorTexture, long depthTexture,
        long motionVectors, long outputTexture,
        int frameId
    );

    public native int generateFrameSimple(long colorTexture, long outputTexture);

    public native int setQualityMode(int qualityMode);

    public native int setSharpness(float sharpness);

    public native int setFrameGenerationEnabled(boolean enabled);

    public native int setReactiveMaskType(int maskType);

    public native int getCurrentVersion();

    public native int[] getSupportedVersions();

    public native String getVersionInfo(int version);

    public native Object getPerformanceStats();

    public native void setDebugMode(boolean enabled);

    public native void printVersionComparison();

    public native int runBenchmark(
        int renderWidth, int renderHeight,
        int outputWidth, int outputHeight
    );

    public boolean autoInitialize(
        int renderWidth, int renderHeight,
        int outputWidth, int outputHeight
    ) {
        if (!libraryLoaded) {
            return false;
        }

        if (!initialize(null)) {
            return false;
        }

        if (!createManager(VERSION_AUTO, QUALITY_QUALITY)) {
            destroy();
            return false;
        }

        int result = initializeVersion(
            renderWidth, renderHeight,
            outputWidth, outputHeight,
            0.3f
        );

        if (result != 0) {
            destroyManager();
            destroy();
            return false;
        }

        initialized = true;
        return true;
    }

    public boolean processFrame(
        long colorTexture, long depthTexture,
        long motionVectors, long outputTexture,
        int frameId
    ) {
        if (!initialized) {
            return false;
        }

        validateTextureHandle(colorTexture, "colorTexture");
        validateTextureHandle(depthTexture, "depthTexture");
        validateTextureHandle(motionVectors, "motionVectors");
        validateTextureHandle(outputTexture, "outputTexture");

        int result = generateFrame(
            colorTexture, depthTexture,
            motionVectors, outputTexture,
            frameId
        );

        return result == 0;
    }

    public boolean setQualityModeSafe(int qualityMode) {
        if (!initialized) {
            return false;
        }

        int result = setQualityMode(qualityMode);
        return result == 0;
    }

    public String getVersionName(int version) {
        switch (version) {
            case VERSION_FSR1: return "FSR 1";
            case VERSION_FSR2: return "FSR 2";
            case VERSION_FSR3: return "FSR 3";
            case VERSION_FSR4: return "FSR 4";
            default: return "Unknown";
        }
    }

    public String[] getAllVersionNames() {
        int[] versions = getSupportedVersions();
        String[] names = new String[versions.length];

        for (int i = 0; i < versions.length; i++) {
            names[i] = getVersionName(versions[i]);
        }

        return names;
    }

    public void cleanup() {
        if (initialized) {
            destroyManager();
            destroy();
            initialized = false;
        }
    }

    @Override
    public void close() {
        cleanup();
    }

    // MIGRATION NOTE: finalize() is deprecated for removal since Java 18 (JEP 421).
    // This class already implements AutoCloseable/close(), which is the preferred
    // cleanup mechanism. Callers should use try-with-resources or explicit close().
    // The finalize() method is retained as a safety net for leaked instances only.
    // Future cleanup: replace with java.lang.ref.Cleaner if a GC-triggered fallback
    // is still needed.
    @Deprecated(since = "9", forRemoval = true)
    @Override
    protected void finalize() throws Throwable {
        try {
            cleanup();
        } finally {
            super.finalize();
        }
    }
}
