package com.framegeneration.fsr3.fsr4;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;

import java.lang.reflect.Method;
import java.lang.reflect.Modifier;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link FSR4AIModelLoader}.
 *
 * <p>Tests the model loader's public API, singleton pattern, state management,
 * and validation logic. No native library or actual model files required —
 * tests verify graceful failure for invalid inputs and correct state transitions.</p>
 */
public class FSR4AIModelLoaderTest {

    @BeforeEach
    void resetSingleton() {
        // Reset singleton state between tests via reflection
        try {
            var field = FSR4AIModelLoader.class.getDeclaredField("instance");
            field.setAccessible(true);
            field.set(null, null);
        } catch (Exception e) {
            // Ignore if reflection fails
        }
    }

    // ========================================================================
    // Singleton pattern
    // ========================================================================

    @Test
    @DisplayName("Singleton: getInstance returns non-null instance")
    void testGetInstanceNotNull() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        assertNotNull(loader, "getInstance should return a non-null instance");
    }

    @Test
    @DisplayName("Singleton: multiple calls return same instance")
    void testSingletonIdentity() {
        FSR4AIModelLoader first = FSR4AIModelLoader.getInstance();
        FSR4AIModelLoader second = FSR4AIModelLoader.getInstance();
        assertSame(first, second, "Singleton should return same instance on repeated calls");
    }

    // ========================================================================
    // Default state
    // ========================================================================

    @Test
    @DisplayName("Default state: model not loaded initially")
    void testDefaultState() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        assertFalse(loader.isModelLoaded(), "Model should not be loaded initially");
        assertNull(loader.getModelData(), "Model data should be null initially");
        assertNull(loader.getModelPath(), "Model path should be null initially");
        assertEquals(0, loader.getModelSize(), "Model size should be 0 initially");
        assertNull(loader.getModelHash(), "Model hash should be null initially");
    }

    // ========================================================================
    // loadModel — validation paths
    // ========================================================================

    @Test
    @DisplayName("loadModel: returns false for null path")
    void testLoadModelNullPath() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        assertFalse(loader.loadModel(null), "Should return false for null path");
        assertFalse(loader.isModelLoaded(), "Model should remain unloaded");
    }

    @Test
    @DisplayName("loadModel: returns false for empty path")
    void testLoadModelEmptyPath() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        assertFalse(loader.loadModel(""), "Should return false for empty path");
        assertFalse(loader.isModelLoaded(), "Model should remain unloaded");
    }

    @Test
    @DisplayName("loadModel: returns false for non-existent file")
    void testLoadModelNonExistentFile() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        assertFalse(loader.loadModel("/nonexistent/path/to/model.bin"),
            "Should return false for non-existent file");
        assertFalse(loader.isModelLoaded(), "Model should remain unloaded");
    }

    // ========================================================================
    // loadModelFromResources — validation paths (P0-03 Fix area)
    // ========================================================================

    @Test
    @DisplayName("loadModelFromResources: returns false for non-existent resource")
    void testLoadModelFromResourcesNonExistent() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        // P0-03 Fix: Method should look up "/models/fsr4/" path (not "/fsr4_models/")
        // and gracefully return false when resource doesn't exist
        assertFalse(loader.loadModelFromResources("nonexistent_model.bin"),
            "Should return false for non-existent resource");
        assertFalse(loader.isModelLoaded(), "Model should remain unloaded");
    }

    @Test
    @DisplayName("loadModelFromResources: returns false for empty resource name")
    void testLoadModelFromResourcesEmptyName() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        assertFalse(loader.loadModelFromResources(""),
            "Should return false for empty resource name");
        assertFalse(loader.isModelLoaded(), "Model should remain unloaded");
    }

    // ========================================================================
    // unloadModel — state reset
    // ========================================================================

    @Test
    @DisplayName("unloadModel: clears all state fields")
    void testUnloadModel() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        // Try loading (will fail but that's OK — we test unload anyway)
        loader.loadModel("/nonexistent/path");

        loader.unloadModel();

        assertFalse(loader.isModelLoaded(), "Model should be unloaded after unloadModel()");
        assertNull(loader.getModelData(), "Model data should be null after unload");
        assertNull(loader.getModelPath(), "Model path should be null after unload");
        assertEquals(0, loader.getModelSize(), "Model size should be 0 after unload");
        assertNull(loader.getModelHash(), "Model hash should be null after unload");
    }

    // ========================================================================
    // getModelInfo — output format
    // ========================================================================

    @Test
    @DisplayName("getModelInfo: returns info string for unloaded model")
    void testGetModelInfoUnloaded() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        String info = loader.getModelInfo();

        assertNotNull(info, "getModelInfo should never return null");
        assertTrue(info.contains("FSR4 AI Model Info"), "Info should contain header");
        assertTrue(info.contains("Loaded: no"), "Info should indicate not loaded");
    }

    @Test
    @DisplayName("getModelInfo: info string never throws for unloaded model")
    void testGetModelInfoDoesNotThrow() {
        FSR4AIModelLoader loader = FSR4AIModelLoader.getInstance();
        assertDoesNotThrow(() -> loader.getModelInfo(),
            "getModelInfo should not throw for unloaded model");
        assertDoesNotThrow(loader::printModelInfo,
            "printModelInfo should not throw for unloaded model");
    }

    // ========================================================================
    // Class structure
    // ========================================================================

    @Test
    @DisplayName("Class structure: validateModelHeader is package-private")
    void testValidateModelHeaderAccessibility() throws NoSuchMethodException {
        Method method = FSR4AIModelLoader.class.getDeclaredMethod("validateModelHeader", byte[].class);
        // Package-private: not public, not private, not protected
        assertFalse(Modifier.isPublic(method.getModifiers()),
            "validateModelHeader should not be public");
        assertFalse(Modifier.isPrivate(method.getModifiers()),
            "validateModelHeader should be package-private (not private)");
    }

    @Test
    @DisplayName("Class structure: has exactly one public static getInstance method")
    void testGetInstanceMethodSignature() throws NoSuchMethodException {
        Method method = FSR4AIModelLoader.class.getDeclaredMethod("getInstance");
        assertTrue(Modifier.isPublic(method.getModifiers()),
            "getInstance should be public");
        assertTrue(Modifier.isStatic(method.getModifiers()),
            "getInstance should be static");
    }

    @Test
    @DisplayName("Class structure: loadModelFromResources exists with correct signature")
    void testLoadModelFromResourcesSignature() throws NoSuchMethodException {
        Method method = FSR4AIModelLoader.class.getDeclaredMethod("loadModelFromResources", String.class);
        assertTrue(Modifier.isPublic(method.getModifiers()),
            "loadModelFromResources should be public");
    }

    @Test
    @DisplayName("Class structure: unloadModel is public and void")
    void testUnloadModelSignature() throws NoSuchMethodException {
        Method method = FSR4AIModelLoader.class.getDeclaredMethod("unloadModel");
        assertTrue(Modifier.isPublic(method.getModifiers()),
            "unloadModel should be public");
        assertEquals(void.class, method.getReturnType(),
            "unloadModel should return void");
    }
}
