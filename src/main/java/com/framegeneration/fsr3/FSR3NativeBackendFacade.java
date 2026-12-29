package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeBackend;
import java.nio.ByteBuffer;

class FSR3NativeBackendFacade {
    private static final NativeBackend IMPL = new NativeBackend();

    public static boolean initialize() { return IMPL.initialize(); }
    public static void shutdown() { IMPL.shutdown(); }
    public static boolean isInitialized() { return IMPL.isInitialized(); }
    public static long getDevice() { return IMPL.getDevice(); }
    public static long getPhysicalDevice() { return IMPL.getPhysicalDevice(); }
    public static String getBackendName() { return IMPL.getBackendName(); }
    public static boolean isGLSharingSupported() { return IMPL.isGLSharingSupported(); }
    public static boolean checkExtensionSupport(String extensionName) { return IMPL.checkExtensionSupport(extensionName); }
    public static boolean isFeatureSupported(String feature) { return IMPL.isFeatureSupported(feature); }
    public static void cleanup(long device) { IMPL.cleanup(device); }
    public static void waitForGPUIdle() { IMPL.waitForGPUIdle(); }
    public static long getCurrentCommandBuffer() { return IMPL.getCurrentCommandBuffer(); }
    public static long createShaderModule(ByteBuffer spirvCode, int stage, int flags) { return IMPL.createShaderModule(spirvCode, stage, flags); }
    public static void destroyShaderModule(long nativeHandle) { IMPL.destroyShaderModule(nativeHandle); }
    public static byte[] compileGlslToSpirv(String source, int stage) { return IMPL.compileGlslToSpirv(source, stage); }
    public static String getBuildInfo() { return IMPL.getBuildInfo(); }
    public static String getLastError() { return IMPL.getLastError(); }
}
