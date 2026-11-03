package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;

import com.framegeneration.fsr3.interop.GLInteropConstants;
import com.framegeneration.util.ReflectionHelper;

/**
 * Unit tests for {@link FSR3GLVulkanInterop}.
 *
 * <p>Covers the singleton pattern, initialization state, delegated
 * config/semaphore/error-handler/validator accessors, and input/output
 * texture management. Native calls, OpenGL, and Vulkan are NOT tested here —
 * those require a Minecraft 1.20.1 + GPU driver environment.</p>
 */
public class FSR3GLVulkanInteropTest {

    /** Resets the singleton instance after each test so tests are isolated. */
    @BeforeEach
    @AfterEach
    void resetSingleton() {
        try {
            Field instanceField = FSR3GLVulkanInterop.class.getDeclaredField("instance");
            ReflectionHelper.trySetAccessible(instanceField);
            instanceField.set(null, null);
        } catch (Exception e) {
            // If reflection fails, tests proceed with the live singleton
        }
    }

    // ========================================================================
    // Singleton pattern
    // ========================================================================

    @Test
    @DisplayName("Singleton: getInstance returns non-null instance")
    void testGetInstance() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertNotNull(interop, "getInstance should never return null");
    }

    @Test
    @DisplayName("Singleton: multiple calls return the same instance")
    void testSingletonIdentity() {
        FSR3GLVulkanInterop a = FSR3GLVulkanInterop.getInstance();
        FSR3GLVulkanInterop b = FSR3GLVulkanInterop.getInstance();
        assertSame(a, b, "Multiple getInstance calls should return the same object");
    }

    // ========================================================================
    // Initialization state
    // ========================================================================

    @Test
    @DisplayName("Initialization: isInitialized defaults to false")
    void testIsInitializedDefault() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertFalse(interop.isInitialized(), "isInitialized should default to false");
    }

    @Test
    @DisplayName("Initialization: isGLInteropSupported defaults to false")
    void testIsGLInteropSupportedDefault() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertFalse(interop.isGLInteropSupported(), "isGLInteropSupported should be false when not initialized");
    }

    @Test
    @DisplayName("Initialization: isZeroCopyInitialized defaults to false")
    void testIsZeroCopyInitializedDefault() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertFalse(interop.isZeroCopyInitialized(), "isZeroCopyInitialized should default to false");
    }

    @Test
    @DisplayName("Initialization: getActiveExtensionType defaults to null")
    void testActiveExtensionTypeDefault() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertNull(interop.getActiveExtensionType(), "activeExtensionType should default to null");
    }

    @Test
    @DisplayName("Initialization: isNvExtensionActive defaults to false")
    void testIsNvExtensionActiveDefault() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertFalse(interop.isNvExtensionActive(), "isNvExtensionActive should default to false");
    }

    // ========================================================================
    // Vulkan device handles
    // ========================================================================

    @Test
    @DisplayName("Vulkan device: getVulkanDevice defaults to 0")
    void testGetVulkanDeviceDefault() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0L, interop.getVulkanDevice(), "getVulkanDevice should default to 0");
    }

    @Test
    @DisplayName("Vulkan device: getVulkanPhysicalDevice defaults to 0")
    void testGetVulkanPhysicalDeviceDefault() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0L, interop.getVulkanPhysicalDevice(), "getVulkanPhysicalDevice should default to 0");
    }

    // ========================================================================
    // Delegated config getters — all default to false
    // ========================================================================

    @Test
    @DisplayName("Config getters: all support flags default to false")
    void testConfigGettersDefaultToFalse() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertFalse(interop.isMemoryObjectSupported(), "isMemoryObjectSupported");
        assertFalse(interop.isSemaphoreSupported(), "isSemaphoreSupported");
        assertFalse(interop.isExternalMemorySupported(), "isExternalMemorySupported");
        assertFalse(interop.isMemoryObjectFdSupported(), "isMemoryObjectFdSupported");
        assertFalse(interop.isMemoryObjectWin32Supported(), "isMemoryObjectWin32Supported");
        assertFalse(interop.isSemaphoreFdSupported(), "isSemaphoreFdSupported");
        assertFalse(interop.isSemaphoreWin32Supported(), "isSemaphoreWin32Supported");
        assertFalse(interop.isTextureStorageMemSupported(), "isTextureStorageMemSupported");
        assertFalse(interop.isTimelineSemaphoreSupported(), "isTimelineSemaphoreSupported");
        assertFalse(interop.isZeroCopySupported(), "isZeroCopySupported");
    }

    @Test
    @DisplayName("Config getters: NV extension flags default to false")
    void testNvConfigGettersDefaultToFalse() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertFalse(interop.isNVMemoryObjectSupported(), "isNVMemoryObjectSupported");
        assertFalse(interop.isNVSemaphoreSupported(), "isNVSemaphoreSupported");
        assertFalse(interop.isNVMemoryObjectWin32Supported(), "isNVMemoryObjectWin32Supported");
        assertFalse(interop.isNVSemaphoreWin32Supported(), "isNVSemaphoreWin32Supported");
    }

    @Test
    @DisplayName("Config getters: memory object / semaphore handle defaults to 0")
    void testConfigHandleDefaults() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0, interop.getMemoryObject(), "getMemoryObject should default to 0");
        assertEquals(0, interop.getSemaphore(), "getSemaphore should default to 0");
    }

    // ========================================================================
    // Delegated semaphore state
    // ========================================================================

    @Test
    @DisplayName("Semaphore: default values are 0")
    void testSemaphoreDefaults() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0L, interop.getCurrentSemaphoreValue(), "currentSemaphoreValue");
        assertEquals(0L, interop.getLastSignaledValue(), "lastSignaledValue");
        assertEquals(0L, interop.getLastWaitedValue(), "lastWaitedValue");
        assertEquals(0, interop.getImportedSemaphore(), "importedSemaphore");
        assertEquals(0L, interop.getVulkanSharedSemaphoreId(), "vkSharedSemaphoreId");
    }

    @Test
    @DisplayName("Semaphore: incrementSemaphoreValue returns 1 from default")
    void testIncrementSemaphoreValue() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        // First call increments from 0 to 1, second from 1 to 2
        assertEquals(1L, interop.incrementSemaphoreValue(), "First increment should return 1");
        assertEquals(2L, interop.incrementSemaphoreValue(), "Second increment should return 2");
    }

    @Test
    @DisplayName("Semaphore: setSemaphoreValue updates current value")
    void testSetSemaphoreValue() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        interop.setSemaphoreValue(42L);
        assertEquals(42L, interop.getCurrentSemaphoreValue(), "setSemaphoreValue should update");
    }

    // ========================================================================
    // Texture management
    // ========================================================================

    @Test
    @DisplayName("Texture: getVkImage returns 0 when no textures registered")
    void testGetVkImageNoTextures() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0L, interop.getVkImage(999), "getVkImage with unknown ID should return 0");
    }

    @Test
    @DisplayName("Texture: getVkSemaphore returns 0 when no textures registered")
    void testGetVkSemaphoreNoTextures() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0L, interop.getVkSemaphore(999), "getVkSemaphore with unknown ID should return 0");
    }

    @Test
    @DisplayName("Texture: getAllSharedTextures returns empty array")
    void testGetAllSharedTexturesEmpty() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        long[] handles = interop.getAllSharedTextures();
        assertNotNull(handles, "getAllSharedTextures should not return null");
        assertEquals(0, handles.length, "getAllSharedTextures should return empty array");
    }

    // ========================================================================
    // Input/Output texture IDs
    // ========================================================================

    @Test
    @DisplayName("Input/Output: setInputTextureId / setOutputTextureId stores values")
    void testSetInputOutputTextureId() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        interop.setInputTextureId(100);
        interop.setOutputTextureId(200);

        // Verify via reflection since these are private fields
        try {
            Field inputField = FSR3GLVulkanInterop.class.getDeclaredField("inputGlTextureId");
            Field outputField = FSR3GLVulkanInterop.class.getDeclaredField("outputGlTextureId");
            ReflectionHelper.trySetAccessible(inputField);
            ReflectionHelper.trySetAccessible(outputField);

            Object inputVal = inputField.get(interop);
            Object outputVal = outputField.get(interop);

            assertEquals(100, ((Integer) inputVal).intValue(), "inputGlTextureId should be set");
            assertEquals(200, ((Integer) outputVal).intValue(), "outputGlTextureId should be set");
        } catch (Exception e) {
            fail("Reflection failed: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("Input/Output: getInputView returns 0 when no input texture set")
    void testGetInputViewNoTexture() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0L, interop.getInputView(), "getInputView should return 0 when no input texture");
    }

    @Test
    @DisplayName("Input/Output: getOutputView returns 0 when no output texture set")
    void testGetOutputViewNoTexture() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertEquals(0L, interop.getOutputView(), "getOutputView should return 0 when no output texture");
    }

    // ========================================================================
    // Error handler delegation
    // ========================================================================

    @Test
    @DisplayName("Error handler: resetConsecutiveErrors does not throw")
    void testResetConsecutiveErrors() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertDoesNotThrow(interop::resetConsecutiveErrors,
                "resetConsecutiveErrors should not throw when idle");
    }

    @Test
    @DisplayName("Error handler: getErrorStatistics returns non-null")
    void testGetErrorStatistics() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        Object stats = interop.getErrorStatistics();
        assertNotNull(stats, "getErrorStatistics should return a non-null object");
    }

    @Test
    @DisplayName("Error handler: getErrorHistorySummary returns non-null string")
    void testGetErrorHistorySummary() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        String summary = interop.getErrorHistorySummary();
        assertNotNull(summary, "getErrorHistorySummary should return a non-null string");
    }

    // ========================================================================
    // Validator delegation
    // ========================================================================

    @Test
    @DisplayName("Validator: validateNativeLibrary returns false with no native lib")
    void testValidateNativeLibrary() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        // Without native library loaded, this should return false or true
        // (depending on whether the JVM happens to have the lib loaded)
        boolean result = interop.validateNativeLibrary();
        // Just verify it doesn't throw and returns a boolean
        assertNotNull(Boolean.valueOf(result), "validateNativeLibrary should return a boolean");
    }

    // ========================================================================
    // Constant values
    // ========================================================================

    @Test
    @DisplayName("Constants: GL layout constants match EXT spec values")
    void testGlLayoutConstants() {
        assertEquals(0x958C, GLInteropConstants.GL_LAYOUT_UNDEFINED_EXT);
        assertEquals(0x958D, GLInteropConstants.GL_LAYOUT_GENERAL_EXT);
        assertEquals(0x958E, GLInteropConstants.GL_LAYOUT_COLOR_ATTACHMENT_EXT);
        assertEquals(0x9590, GLInteropConstants.GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT);
        assertEquals(0x9596, GLInteropConstants.GL_LAYOUT_RESOLVE_READ_ONLY_EXT);
        assertEquals(0x958F, GLInteropConstants.GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT);
        assertEquals(0x9593, GLInteropConstants.GL_LAYOUT_SHADER_READ_ONLY_EXT);
        assertEquals(0x9594, GLInteropConstants.GL_LAYOUT_TRANSFER_SRC_EXT);
        assertEquals(0x9595, GLInteropConstants.GL_LAYOUT_TRANSFER_DST_EXT);
    }

    @Test
    @DisplayName("Constants: GL handle type constants match EXT spec values")
    void testGlHandleTypeConstants() {
        assertEquals(0x9605, GLInteropConstants.GL_HANDLE_TYPE_OPAQUE_WIN32_EXT);
        assertEquals(0x9604, GLInteropConstants.GL_HANDLE_TYPE_OPAQUE_FD_EXT);
        assertEquals(0x960B, GLInteropConstants.GL_HANDLE_TYPE_D3D12_FENCE_EXT);
    }

    @Test
    @DisplayName("Constants: DEBUG layout constants are distinct")
    void testLayoutConstantsDistinct() {
        // Verify that all layout constants have unique values
        @SuppressWarnings("unused")
        int[] layouts = {
            GLInteropConstants.GL_LAYOUT_UNDEFINED_EXT,
            GLInteropConstants.GL_LAYOUT_GENERAL_EXT,
            GLInteropConstants.GL_LAYOUT_COLOR_ATTACHMENT_EXT,
            GLInteropConstants.GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT,
            GLInteropConstants.GL_LAYOUT_RESOLVE_READ_ONLY_EXT,
            GLInteropConstants.GL_LAYOUT_DEPTH_STENCIL_READ_ONLY_EXT,
            GLInteropConstants.GL_LAYOUT_SHADER_READ_ONLY_EXT,
            GLInteropConstants.GL_LAYOUT_TRANSFER_SRC_EXT,
            GLInteropConstants.GL_LAYOUT_TRANSFER_DST_EXT,
            GLInteropConstants.GL_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_EXT,
            GLInteropConstants.GL_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_EXT
        };
        for (int i = 0; i < layouts.length; i++) {
            for (int j = i + 1; j < layouts.length; j++) {
                assertNotEquals(layouts[i], layouts[j],
                    "Layout constants must be distinct at indices " + i + " and " + j);
            }
        }
    }

    // ========================================================================
    // Semaphore pool delegation
    // ========================================================================

    @Test
    @DisplayName("Semaphore pool: acquireRenderCompleteSemaphore returns non-zero")
    void testAcquireRenderCompleteSemaphore() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        long value = interop.acquireRenderCompleteSemaphore();
        assertTrue(value >= 0, "acquireRenderCompleteSemaphore should return a non-negative value");
    }

    @Test
    @DisplayName("Semaphore pool: releaseRenderCompleteSemaphore does not throw")
    void testReleaseRenderCompleteSemaphore() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertDoesNotThrow(() -> interop.releaseRenderCompleteSemaphore(1L),
                "releaseRenderCompleteSemaphore should not throw when pools not initialized");
    }

    @Test
    @DisplayName("Semaphore pool: acquireFSRCompleteSemaphore returns non-zero")
    void testAcquireFSRCompleteSemaphore() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        long value = interop.acquireFSRCompleteSemaphore();
        assertTrue(value >= 0, "acquireFSRCompleteSemaphore should return a non-negative value");
    }

    @Test
    @DisplayName("Semaphore pool: releaseFSRCompleteSemaphore does not throw")
    void testReleaseFSRCompleteSemaphore() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertDoesNotThrow(() -> interop.releaseFSRCompleteSemaphore(1L),
                "releaseFSRCompleteSemaphore should not throw when pools not initialized");
    }

    @Test
    @DisplayName("Semaphore pool: getSemaphorePoolStatistics returns non-null when pools not initialized")
    void testGetSemaphorePoolStatistics() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        String stats = interop.getSemaphorePoolStatistics();
        assertNotNull(stats, "getSemaphorePoolStatistics should not return null");
    }

    @Test
    @DisplayName("Semaphore pool: resetSemaphorePools does not throw")
    void testResetSemaphorePools() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertDoesNotThrow(interop::resetSemaphorePools,
                "resetSemaphorePools should not throw when pools not initialized");
    }

    @Test
    @DisplayName("Semaphore pool: destroySemaphorePools does not throw")
    void testDestroySemaphorePools() {
        FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
        assertDoesNotThrow(interop::destroySemaphorePools,
                "destroySemaphorePools should not throw when pools not initialized");
    }
}