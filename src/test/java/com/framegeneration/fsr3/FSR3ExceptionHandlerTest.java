package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Method;

import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;
import com.framegeneration.util.ReflectionHelper;

/**
 * Unit tests for {@link FSR3ExceptionHandler}.
 *
 * <p>Covers error classification, Vulkan result string mapping, error history management,
 * error statistics, exception summary formatting, and user-friendly message generation.
 * No native/JNI/Vulkan/Minecraft runtime dependencies — all tests run in headless CI.</p>
 */
public class FSR3ExceptionHandlerTest {

    @BeforeEach
    void setUp() {
        // Ensure clean state before each test
        FSR3ExceptionHandler.resetErrorStatistics();
        FSR3ExceptionHandler.clearErrorHistory();
    }

    // ========================================================================
    // Private constructor (singleton)
    // ========================================================================

    @Test
    @DisplayName("Private constructor: class is not instantiable via new")
    @SuppressWarnings("unused")
    void testPrivateConstructor() throws Exception {
        java.lang.reflect.Constructor<FSR3ExceptionHandler> ctor =
            FSR3ExceptionHandler.class.getDeclaredConstructor();
        assertTrue(java.lang.reflect.Modifier.isPrivate(ctor.getModifiers()),
                "Constructor must be private for singleton");
        ctor.setAccessible(true);
        FSR3ExceptionHandler instance = ctor.newInstance();
        assertNotNull(instance, "Reflection-based instantiation should succeed");
        ctor.setAccessible(false);
    }

    // ========================================================================
    // Error classification (private classifyError via reflection)
    // ========================================================================

    /**
     * Creates an FSR3ExceptionHandler instance via reflection for testing
     * private instance methods.
     */
    private static FSR3ExceptionHandler createHandlerInstance() throws Exception {
        java.lang.reflect.Constructor<FSR3ExceptionHandler> ctor =
            FSR3ExceptionHandler.class.getDeclaredConstructor();
        ctor.setAccessible(true);
        FSR3ExceptionHandler instance = ctor.newInstance();
        ctor.setAccessible(false);
        return instance;
    }

    @Test
    @DisplayName("classifyError: null exception returns UNKNOWN_ERROR")
    void testClassifyErrorNull() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, (Throwable) null);
        assertSame(FSR3FallbackManager.ErrorType.UNKNOWN_ERROR, result,
                "null exception should map to UNKNOWN_ERROR");
    }

    @Test
    @DisplayName("classifyError: UnsatisfiedLinkError returns NATIVE_LIBRARY_ERROR")
    void testClassifyErrorUnsatisfiedLink() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new UnsatisfiedLinkError("DLL not found");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.NATIVE_LIBRARY_ERROR, result,
                "UnsatisfiedLinkError should map to NATIVE_LIBRARY_ERROR");
    }

    @Test
    @DisplayName("classifyError: Vulkan device lost returns VULKAN_DEVICE_LOST")
    void testClassifyErrorVulkanDeviceLost() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("Vulkan device_lost error");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.VULKAN_DEVICE_LOST, result);
    }

    @Test
    @DisplayName("classifyError: Vulkan out of memory returns VULKAN_OUT_OF_MEMORY")
    void testClassifyErrorVulkanOom() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("VK_ERROR_OUT_OF_MEMORY during swapchain creation");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.VULKAN_OUT_OF_MEMORY, result);
    }

    @Test
    @DisplayName("classifyError: Vulkan surface lost returns VULKAN_SURFACE_LOST")
    void testClassifyErrorVulkanSurfaceLost() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("surface_lost KHR error");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.VULKAN_SURFACE_LOST, result);
    }

    @Test
    @DisplayName("classifyError: Vulkan out of date returns VULKAN_OUT_OF_DATE")
    void testClassifyErrorVulkanOutOfDate() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("Vulkan out_of_date KHR");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.VULKAN_OUT_OF_DATE, result);
    }

    @Test
    @DisplayName("classifyError: generic Vulkan error returns VULKAN_UNKNOWN_ERROR")
    void testClassifyErrorVulkanUnknown() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        // A Vulkan exception class name triggers the Vulkan path, but no specific sub-type match
        Throwable ex = new RuntimeException("Vulkan swapchain init failed");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.VULKAN_UNKNOWN_ERROR, result,
                "Generic Vulkan error should map to VULKAN_UNKNOWN_ERROR");
    }

    @Test
    @DisplayName("classifyError: FSR context error returns FSR_CONTEXT_ERROR")
    void testClassifyErrorFsrContext() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("fsr context creation failed");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.FSR_CONTEXT_ERROR, result);
    }

    @Test
    @DisplayName("classifyError: FSR dispatch error returns FSR_DISPATCH_ERROR")
    void testClassifyErrorFsrDispatch() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("FFX dispatch error");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.FSR_DISPATCH_ERROR, result);
    }

    @Test
    @DisplayName("classifyError: memory error returns MEMORY_ERROR")
    void testClassifyErrorMemory() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("OutOfMemoryError: allocation failed");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.MEMORY_ERROR, result);
    }

    @Test
    @DisplayName("classifyError: OpenGL extension error returns OPENGL_EXTENSION_ERROR")
    void testClassifyErrorOpenGlExtension() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("gl_ext extension not supported");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.OPENGL_EXTENSION_ERROR, result);
    }

    @Test
    @DisplayName("classifyError: unrecognized error returns UNKNOWN_ERROR")
    void testClassifyErrorUnknown() throws Exception {
        Method method = FSR3ExceptionHandler.class.getDeclaredMethod("classifyError", Throwable.class);
        FSR3ExceptionHandler handler = createHandlerInstance();
        ReflectionHelper.trySetAccessible(method);
        Throwable ex = new RuntimeException("some random error");
        Object result = ReflectionHelper.safeInvokeMethod(method, handler, ex);
        assertSame(FSR3FallbackManager.ErrorType.UNKNOWN_ERROR, result);
    }

    // ========================================================================
    // vkResultToString
    // ========================================================================

    @Test
    @DisplayName("vkResultToString: known success result")
    void testVkResultToStringSuccess() {
        assertEquals("VK_SUCCESS", FSR3ExceptionHandler.vkResultToString(FSR3Constants.VK_SUCCESS));
    }

    @Test
    @DisplayName("vkResultToString: known error: device lost")
    void testVkResultToStringDeviceLost() {
        assertEquals("VK_ERROR_DEVICE_LOST",
            FSR3ExceptionHandler.vkResultToString(FSR3Constants.VK_ERROR_DEVICE_LOST));
    }

    @Test
    @DisplayName("vkResultToString: known error: out of date KHR")
    void testVkResultToStringOutOfDate() {
        assertEquals("VK_ERROR_OUT_OF_DATE_KHR",
            FSR3ExceptionHandler.vkResultToString(FSR3Constants.VK_ERROR_OUT_OF_DATE_KHR));
    }

    @Test
    @DisplayName("vkResultToString: known error: surface lost KHR")
    void testVkResultToStringSurfaceLost() {
        assertEquals("VK_ERROR_SURFACE_LOST_KHR",
            FSR3ExceptionHandler.vkResultToString(FSR3Constants.VK_ERROR_SURFACE_LOST_KHR));
    }

    @Test
    @DisplayName("vkResultToString: unknown result returns formatted string")
    void testVkResultToStringUnknown() {
        String result = FSR3ExceptionHandler.vkResultToString(-99999);
        assertTrue(result.startsWith("UNKNOWN_VK_RESULT("), "Unknown result should start with UNKNOWN_VK_RESULT(");
        assertTrue(result.contains("-99999"), "Unknown result should contain the original code");
    }

    @Test
    @DisplayName("vkResultToString: known extension error codes")
    void testVkResultToStringExtensionErrors() {
        assertEquals("VK_ERROR_VALIDATION_FAILED_EXT",
            FSR3ExceptionHandler.vkResultToString(FSR3Constants.VK_ERROR_VALIDATION_FAILED_EXT));
        assertEquals("VK_ERROR_FRAGMENTATION",
            FSR3ExceptionHandler.vkResultToString(FSR3Constants.VK_ERROR_FRAGMENTATION));
    }

    // ========================================================================
    // Error history management
    // ========================================================================

    @Test
    @DisplayName("getErrorHistory: starts with initial header after clear")
    void testErrorHistoryInitial() {
        FSR3ExceptionHandler.clearErrorHistory();
        String history = FSR3ExceptionHandler.getErrorHistory();
        assertTrue(history.startsWith("=== FSR3 Exception Handler ==="),
                "Error history should start with the initial header");
    }

    @Test
    @DisplayName("clearErrorHistory: resets to initial state")
    void testClearErrorHistory() {
        FSR3ExceptionHandler.clearErrorHistory();
        String history = FSR3ExceptionHandler.getErrorHistory();
        assertTrue(history.contains("FSR3 Exception Handler"));
        // After clear, there should be no additional entries (just the header + newline)
        assertTrue(history.startsWith("=== FSR3 Exception Handler ==="),
                "History should contain only the initial header after clear");
    }

    // ========================================================================
    // Error statistics
    // ========================================================================

    @Test
    @DisplayName("resetErrorStatistics: total count starts at zero")
    void testErrorStatisticsTotalCountZero() {
        FSR3ExceptionHandler.resetErrorStatistics();
        assertEquals(0, FSR3ExceptionHandler.getTotalErrorCount());
    }

    @Test
    @DisplayName("getErrorCountByType: non-existent type returns zero")
    void testErrorCountByTypeNonExistent() {
        FSR3ExceptionHandler.resetErrorStatistics();
        assertEquals(0, FSR3ExceptionHandler.getErrorCountByType("NonExistentError"));
    }

    @Test
    @DisplayName("getErrorStatistics: includes header after reset")
    void testGetErrorStatisticsAfterReset() {
        FSR3ExceptionHandler.resetErrorStatistics();
        String stats = FSR3ExceptionHandler.getErrorStatistics();
        assertTrue(startsContainsIgnoreCase(stats, "FSR3 Error Statistics"),
                "Error statistics should contain header");
        assertTrue(stats.contains("Total errors: 0"),
                "Error statistics should show zero total errors after reset");
    }

    // ========================================================================
    // getExceptionSummary
    // ========================================================================

    @Test
    @DisplayName("getExceptionSummary: null returns empty string")
    void testGetExceptionSummaryNull() {
        assertEquals("", FSR3ExceptionHandler.getExceptionSummary(null));
    }

    @Test
    @DisplayName("getExceptionSummary: normal exception returns class and message")
    void testGetExceptionSummaryNormal() {
        Throwable ex = new IllegalArgumentException("invalid value");
        String summary = FSR3ExceptionHandler.getExceptionSummary(ex);
        assertTrue(summary.contains("IllegalArgumentException"),
                "Summary should contain exception class simple name");
        assertTrue(summary.contains("invalid value"),
                "Summary should contain exception message");
    }

    @Test
    @DisplayName("getExceptionSummary: exception with null message")
    void testGetExceptionSummaryNullMessage() {
        Throwable ex = new NullPointerException();
        String summary = FSR3ExceptionHandler.getExceptionSummary(ex);
        assertTrue(summary.contains("NullPointerException"),
                "Summary should contain class name even without message");
        // Should still work when getMessage returns null
        assertNotNull(summary);
    }

    // ========================================================================
    // createUserFriendlyMessage
    // ========================================================================

    @Test
    @DisplayName("createUserFriendlyMessage: null returns empty string")
    void testCreateUserFriendlyMessageNull() {
        assertEquals("", FSR3ExceptionHandler.createUserFriendlyMessage(null));
    }

    @Test
    @DisplayName("createUserFriendlyMessage: UnsatisfiedLinkError mentions DLL and VC++")
    void testCreateUserFriendlyUnsatisfiedLink() {
        Throwable ex = new UnsatisfiedLinkError("DLL not found");
        String msg = FSR3ExceptionHandler.createUserFriendlyMessage(ex);
        assertTrue(msg.contains("Native library"), "Should mention native library");
        assertTrue(msg.contains("VC++"), "Should mention Visual C++ Redistributable");
        assertTrue(msg.contains("drivers"), "Should mention GPU drivers");
    }

    @Test
    @DisplayName("createUserFriendlyMessage: Vulkan error mentions runtime")
    void testCreateUserFriendlyVulkan() {
        Throwable ex = new RuntimeException("Vulkan driver error");
        String msg = FSR3ExceptionHandler.createUserFriendlyMessage(ex);
        assertTrue(msg.contains("Vulkan"), "Should mention Vulkan");
        assertTrue(msg.contains("drivers"), "Should suggest updating drivers");
    }

    @Test
    @DisplayName("createUserFriendlyMessage: memory error suggests lowering resolution")
    void testCreateUserFriendlyMemory() {
        Throwable ex = new OutOfMemoryError("Java heap space");
        String msg = FSR3ExceptionHandler.createUserFriendlyMessage(ex);
        assertTrue(msg.contains("memory"), "Should mention memory in the message");
        assertTrue(msg.contains("resolution"), "Should suggest lowering resolution");
    }

    @Test
    @DisplayName("createUserFriendlyMessage: OpenGL extension error mentions extension")
    void testCreateUserFriendlyOpenGl() {
        Throwable ex = new RuntimeException("gl_ext required extension missing");
        String msg = FSR3ExceptionHandler.createUserFriendlyMessage(ex);
        assertTrue(msg.contains("OpenGL"), "Should mention OpenGL");
        assertTrue(msg.contains("extension"), "Should mention extension");
    }

    @Test
    @DisplayName("createUserFriendlyMessage: unknown error falls through to generic message")
    void testCreateUserFriendlyUnknown() {
        Throwable ex = new RuntimeException("something unexpected happened");
        String msg = FSR3ExceptionHandler.createUserFriendlyMessage(ex);
        assertTrue(msg.contains("Unexpected error"), "Should mention unexpected error");
        assertTrue(msg.contains("RuntimeException"), "Should include the error class name");
        assertTrue(msg.contains("something unexpected"), "Should include the error message");
    }

    // ========================================================================
    // Helper — case-insensitive prefix check for multi-line strings
    // ========================================================================

    private static boolean startsContainsIgnoreCase(String str, String substring) {
        if (str == null || substring == null) return false;
        return str.toLowerCase().contains(substring.toLowerCase());
    }
}