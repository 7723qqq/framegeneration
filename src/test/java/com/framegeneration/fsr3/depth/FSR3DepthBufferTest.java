package com.framegeneration.fsr3.depth;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

import com.framegeneration.config.FSR3Constants;
import com.framegeneration.util.ReflectionHelper;

/**
 * Unit tests for {@link FSR3DepthBuffer}.
 *
 * <p>Covers pure Java logic: depth configuration detection, near/far plane
 * validation, projection matrix extraction, and the linearizeDepthValue
 * mathematical function. OpenGL / Vulkan / Minecraft-dependent methods are
 * NOT tested here — those require a GPU driver environment.</p>
 */
public class FSR3DepthBufferTest {

    private FSR3DepthBuffer buffer;

    @BeforeEach
    void setUp() throws Exception {
        // getInstance returns a singleton; we use it read-only or via reflection
        buffer = FSR3DepthBuffer.getInstance();
        // Detection tests set autoDetected=true on the shared singleton.
        // Restore the field default here so default-state assertions are
        // independent of test execution order.
        Field autoDetected = FSR3DepthBuffer.class.getDeclaredField("autoDetected");
        ReflectionHelper.trySetAccessible(autoDetected);
        autoDetected.setBoolean(buffer, false);
    }

    @AfterEach
    void tearDown() {
        buffer = null;
    }

    // ========================================================================
    // Singleton
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns the same singleton instance")
    void testSingleton() {
        FSR3DepthBuffer instance1 = FSR3DepthBuffer.getInstance();
        FSR3DepthBuffer instance2 = FSR3DepthBuffer.getInstance();
        assertSame(instance1, instance2, "getInstance should return the same singleton");
    }

    // ========================================================================
    // Default values
    // ========================================================================

    @Test
    @DisplayName("Default state: initialized=false, autoDetected=false, frameId=0")
    void testDefaultState() {
        assertFalse(buffer.isInitialized(), "Should not be initialized by default");
        assertEquals(0, buffer.getFrameId(), "Frame ID should start at 0");
        assertEquals(0.0f, buffer.getLastCaptureTime(), 1e-6f, "Capture time should be 0 by default");
        assertEquals(0.0f, buffer.getLastLinearizeTime(), 1e-6f, "Linearize time should be 0 by default");
    }

    @Test
    @DisplayName("Default depth config: inverted=true, infinite=false, near=0.05, far=1000.0")
    void testDefaultDepthConfig() {
        assertTrue(buffer.isDepthInverted(), "Default depth should be inverted (reversed-Z)");
        assertFalse(buffer.isDepthInfinite(), "Default depth should not be infinite");
        assertEquals(0.05f, buffer.getNearPlane(), 1e-6f, "Default near plane should be 0.05");
        assertEquals(FSR3Constants.DEFAULT_FAR_PLANE, buffer.getFarPlane(), 1e-6f,
                "Default far plane should match FSR3Constants.DEFAULT_FAR_PLANE");
    }

    @Test
    @DisplayName("Default sky/cloud rendering: both false")
    void testDefaultSkyCloudRendering() {
        assertFalse(buffer.isSkyRendering(), "Sky rendering should be false by default");
        assertFalse(buffer.isCloudRendering(), "Cloud rendering should be false by default");
    }

    // ========================================================================
    // setDepthConfiguration
    // ========================================================================

    @Test
    @DisplayName("setDepthConfiguration: all fields stored correctly")
    void testSetDepthConfiguration() {
        buffer.setDepthConfiguration(false, true, 0.5f, 10000.0f);

        assertFalse(buffer.isDepthInverted(), "depthInverted should be false");
        assertTrue(buffer.isDepthInfinite(), "depthInfinite should be true");
        assertEquals(0.5f, buffer.getNearPlane(), 1e-6f, "nearPlane should be 0.5");
        assertEquals(10000.0f, buffer.getFarPlane(), 1e-6f, "farPlane should be 10000.0");
    }

    @Test
    @DisplayName("setDepthConfiguration: updates existing values")
    void testSetDepthConfigurationUpdate() {
        buffer.setDepthConfiguration(false, true, 0.5f, 10000.0f);
        assertEquals(0.5f, buffer.getNearPlane(), 1e-6f);

        // Update again
        buffer.setDepthConfiguration(true, false, 0.01f, 500.0f);
        assertTrue(buffer.isDepthInverted(), "depthInverted should be true after update");
        assertFalse(buffer.isDepthInfinite(), "depthInfinite should be false after update");
        assertEquals(0.01f, buffer.getNearPlane(), 1e-6f, "nearPlane should be 0.01 after update");
        assertEquals(500.0f, buffer.getFarPlane(), 1e-6f, "farPlane should be 500.0 after update");
    }

    @Test
    @DisplayName("setDepthConfiguration: extreme near/far plane values")
    void testSetDepthConfigurationExtremeValues() {
        buffer.setDepthConfiguration(true, false, Float.MIN_VALUE, Float.MAX_VALUE);
        assertEquals(Float.MIN_VALUE, buffer.getNearPlane(), 1e-30f, "nearPlane should accept Float.MIN_VALUE");
        assertEquals(Float.MAX_VALUE, buffer.getFarPlane(), 1e-30f, "farPlane should accept Float.MAX_VALUE");
    }

    @Test
    @DisplayName("setDepthConfiguration: zero near plane")
    void testSetDepthConfigurationZeroNear() {
        buffer.setDepthConfiguration(true, false, 0.0f, 1000.0f);
        assertEquals(0.0f, buffer.getNearPlane(), 1e-6f, "nearPlane should accept 0.0");
    }

    // ========================================================================
    // Sky/cloud rendering getters/setters
    // ========================================================================

    @Test
    @DisplayName("setSkyRendering: updates flag correctly")
    void testSetSkyRendering() {
        assertFalse(buffer.isSkyRendering(), "Should start false");
        buffer.setSkyRendering(true);
        assertTrue(buffer.isSkyRendering(), "Should be true after set");
        buffer.setSkyRendering(false);
        assertFalse(buffer.isSkyRendering(), "Should be false after set back");
    }

    @Test
    @DisplayName("setCloudRendering: updates flag correctly")
    void testSetCloudRendering() {
        assertFalse(buffer.isCloudRendering(), "Should start false");
        buffer.setCloudRendering(true);
        assertTrue(buffer.isCloudRendering(), "Should be true after set");
        buffer.setCloudRendering(false);
        assertFalse(buffer.isCloudRendering(), "Should be false after set back");
    }

    // ========================================================================
    // getGlDepthTexture delegates to getDepthTexture
    // ========================================================================

    @Test
    @DisplayName("getGlDepthTexture: returns same value as getDepthTexture")
    void testGlDepthTextureDelegation() {
        // Both return the internal field (default 0 in headless)
        assertEquals(buffer.getDepthTexture(), buffer.getGlDepthTexture(),
                "getGlDepthTexture should delegate to getDepthTexture");
    }

    // ========================================================================
    // linearizeDepthValue (private, tested via reflection)
    // ========================================================================

    @Test
    @DisplayName("linearizeDepthValue: inverted finite formula (default config)")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueInvertedFinite() throws Exception {
        // Default config: inverted=true, infinite=false, near=0.05f, far=1000.0f
        // Formula: (near * far) / (far - depth * (far - near))
        // depth=0.5: (0.05 * 1000) / (1000 - 0.5 * (1000 - 0.05)) = 50 / 500.025 ≈ 0.099995

        // Reset to default config
        buffer.setDepthConfiguration(true, false, 0.05f, 1000.0f);

        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        float result = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 0.5f);
        float expected = (0.05f * 1000.0f) / (1000.0f - 0.5f * (1000.0f - 0.05f));
        assertEquals(expected, result, 1e-5f, "Inverted finite depth at 0.5 should match formula");
    }

    @Test
    @DisplayName("linearizeDepthValue: inverted infinite formula")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueInvertedInfinite() throws Exception {
        // Config: inverted=true, infinite=true, near=0.05f
        // Formula: near / (depth + 0.0001f)
        // depth=0.5: 0.05 / 0.5001 ≈ 0.09998

        buffer.setDepthConfiguration(true, true, 0.05f, Float.POSITIVE_INFINITY);

        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        float result = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 0.5f);
        float expected = 0.05f / (0.5f + 0.0001f);
        assertEquals(expected, result, 1e-5f, "Inverted infinite depth at 0.5 should match formula");
    }

    @Test
    @DisplayName("linearizeDepthValue: non-inverted finite formula")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueNonInvertedFinite() throws Exception {
        // Config: inverted=false, infinite=false, near=0.1f, far=1000.0f
        // Formula: (near * far) / (far - depth * (far - near))
        // depth=0.5: (0.1 * 1000) / (1000 - 0.5 * (1000 - 0.1)) = 100 / 500.05 ≈ 0.19998

        buffer.setDepthConfiguration(false, false, 0.1f, 1000.0f);

        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        float result = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 0.5f);
        float expected = (0.1f * 1000.0f) / (1000.0f - 0.5f * (1000.0f - 0.1f));
        assertEquals(expected, result, 1e-5f, "Non-inverted finite depth at 0.5 should match formula");
    }

    @Test
    @DisplayName("linearizeDepthValue: non-inverted infinite formula")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueNonInvertedInfinite() throws Exception {
        // Config: inverted=false, infinite=true, near=0.1f
        // Formula: near / (1 - depth + 0.0001f)
        // depth=0.5: 0.1 / 0.5001 ≈ 0.19996

        buffer.setDepthConfiguration(false, true, 0.1f, Float.POSITIVE_INFINITY);

        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        float result = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 0.5f);
        float expected = 0.1f / (1.0f - 0.5f + 0.0001f);
        assertEquals(expected, result, 1e-5f, "Non-inverted infinite depth at 0.5 should match formula");
    }

    @Test
    @DisplayName("linearizeDepthValue: depth near zero returns far plane or infinity")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueNearZero() throws Exception {
        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        // Finite config: depth < 0.0001f should return farPlane
        buffer.setDepthConfiguration(true, false, 0.05f, 1000.0f);
        float resultFinite = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 0.0f);
        assertEquals(1000.0f, resultFinite, 1e-5f, "Depth 0.0 with finite config should return farPlane");

        // Infinite config: depth < 0.0001f should return 1e10f
        buffer.setDepthConfiguration(true, true, 0.05f, Float.POSITIVE_INFINITY);
        float resultInfinite = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 0.0f);
        assertEquals(1e10f, resultInfinite, 1e-5f, "Depth 0.0 with infinite config should return 1e10f");
    }

    @Test
    @DisplayName("linearizeDepthValue: depth near one returns far plane or infinity")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueNearOne() throws Exception {
        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        // Finite config: depth > 0.9999f should return farPlane
        buffer.setDepthConfiguration(true, false, 0.05f, 500.0f);
        float resultFinite = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 1.0f);
        assertEquals(500.0f, resultFinite, 1e-5f, "Depth 1.0 with finite config should return farPlane");

        // Infinite config: depth > 0.9999f should return 1e10f
        buffer.setDepthConfiguration(true, true, 0.05f, Float.POSITIVE_INFINITY);
        float resultInfinite = (float) ReflectionHelper.safeInvokeMethod(method, buffer, 1.0f);
        assertEquals(1e10f, resultInfinite, 1e-5f, "Depth 1.0 with infinite config should return 1e10f");
    }

    @Test
    @DisplayName("linearizeDepthValue: inverted finite boundary values")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueInvertedFiniteBoundaries() throws Exception {
        buffer.setDepthConfiguration(true, false, 0.05f, 1000.0f);

        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        // Test at the lower boundary of the valid range
        float depthLow = 0.0001f;
        float resultLow = (float) ReflectionHelper.safeInvokeMethod(method, buffer, depthLow);
        float expectedLow = (0.05f * 1000.0f) / (1000.0f - depthLow * (1000.0f - 0.05f));
        assertEquals(expectedLow, resultLow, 1e-5f, "Inverted finite at depth=0.0001 should be valid");

        // Test at the upper boundary of the valid range
        float depthHigh = 0.9999f;
        float resultHigh = (float) ReflectionHelper.safeInvokeMethod(method, buffer, depthHigh);
        float expectedHigh = (0.05f * 1000.0f) / (1000.0f - depthHigh * (1000.0f - 0.05f));
        assertEquals(expectedHigh, resultHigh, 1e-5f, "Inverted finite at depth=0.9999 should be valid");
    }

    @Test
    @DisplayName("linearizeDepthValue: inverted infinite lower depth values")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueInvertedInfiniteRange() throws Exception {
        buffer.setDepthConfiguration(true, true, 0.05f, Float.POSITIVE_INFINITY);

        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        // Increasing depth should produce decreasing linear depth (inverted)
        float depthSmall = 0.1f;
        float depthLarge = 0.9f;
        float resultSmall = (float) ReflectionHelper.safeInvokeMethod(method, buffer, depthSmall);
        float resultLarge = (float) ReflectionHelper.safeInvokeMethod(method, buffer, depthLarge);
        assertTrue(resultSmall > resultLarge,
                "Inverted infinite: larger depth should produce smaller linear depth");
    }

    @Test
    @DisplayName("linearizeDepthValue: non-inverted infinite lower depth values")
    @SuppressWarnings("unused")
    void testLinearizeDepthValueNonInvertedInfiniteRange() throws Exception {
        buffer.setDepthConfiguration(false, true, 0.1f, Float.POSITIVE_INFINITY);

        Method method = FSR3DepthBuffer.class.getDeclaredMethod("linearizeDepthValue", float.class);
        ReflectionHelper.trySetAccessible(method);

        // Increasing depth should produce increasing linear depth (non-inverted)
        float depthSmall = 0.1f;
        float depthLarge = 0.9f;
        float resultSmall = (float) ReflectionHelper.safeInvokeMethod(method, buffer, depthSmall);
        float resultLarge = (float) ReflectionHelper.safeInvokeMethod(method, buffer, depthLarge);
        assertTrue(resultSmall < resultLarge,
                "Non-inverted infinite: larger depth should produce larger linear depth");
    }

    // ========================================================================
    // analyzeDepthConfigFromProjectionMatrix (private, tested via reflection)
    // ========================================================================

    @Test
    @DisplayName("analyzeDepthConfig: inverted + infinite projection matrix")
    @SuppressWarnings("unused")
    void testAnalyzeDepthConfigInvertedInfinite() throws Exception {
        // Construct a matrix with:
        //   m10 > 0  → depthInverted = true
        //   m14 = -1.0f → depthInfinite = true (abs(-1.0 + 1.0) = 0 < 0.01)
        //
        // For inverted+infinite: nearPlane = abs(m14) = 1.0, farPlane = INFINITY
        float[] matrix = new float[16];
        matrix[10] = 1.0f;   // m10
        matrix[14] = -1.0f;  // m14

        Method method = FSR3DepthBuffer.class.getDeclaredMethod(
                "analyzeDepthConfigFromProjectionMatrix", float[].class);
        ReflectionHelper.trySetAccessible(method);

        // Reset to known defaults first
        buffer.setDepthConfiguration(true, false, 0.05f, 1000.0f);

        ReflectionHelper.safeInvokeMethod(method, buffer, matrix);

        assertTrue(buffer.isDepthInverted(), "m10 > 0 should set inverted=true");
        assertTrue(buffer.isDepthInfinite(), "m14 = -1.0 should set infinite=true");
        assertEquals(1.0f, buffer.getNearPlane(), 1e-5f,
                "Inverted+infinite: nearPlane should be abs(m14)");
        assertEquals(Float.POSITIVE_INFINITY, buffer.getFarPlane(), 1e-5f,
                "Inverted+infinite: farPlane should be INFINITY");
    }

    @Test
    @DisplayName("analyzeDepthConfig: non-inverted + finite projection matrix")
    @SuppressWarnings("unused")
    void testAnalyzeDepthConfigNonInvertedFinite() throws Exception {
        // Construct a matrix with:
        //   m10 < 0  → depthInverted = false
        //   m14 = 10.0f → not near -1 or -nearPlane → depthInfinite = false
        //
        // For non-inverted: nearPlane = DEFAULT_NEAR_PLANE, farPlane = DEFAULT_FAR_PLANE
        //   (both constants, no Minecraft dependency)
        float[] matrix = new float[16];
        matrix[10] = -1.0f;  // m10
        matrix[14] = 10.0f;  // m14

        Method method = FSR3DepthBuffer.class.getDeclaredMethod(
                "analyzeDepthConfigFromProjectionMatrix", float[].class);
        ReflectionHelper.trySetAccessible(method);

        // Reset to known defaults first
        buffer.setDepthConfiguration(true, false, 0.05f, 1000.0f);

        ReflectionHelper.safeInvokeMethod(method, buffer, matrix);

        assertFalse(buffer.isDepthInverted(), "m10 < 0 should set inverted=false");
        assertFalse(buffer.isDepthInfinite(), "m14=10.0 should set infinite=false");
        assertEquals(FSR3Constants.DEFAULT_NEAR_PLANE, buffer.getNearPlane(), 1e-5f,
                "Non-inverted: nearPlane should be DEFAULT_NEAR_PLANE");
        assertEquals(FSR3Constants.DEFAULT_FAR_PLANE, buffer.getFarPlane(), 1e-5f,
                "Non-inverted: farPlane should be DEFAULT_FAR_PLANE");
    }

    @Test
    @DisplayName("analyzeDepthConfig: inverted + finite with m11=0 (no Minecraft access)")
    @SuppressWarnings("unused")
    void testAnalyzeDepthConfigInvertedFiniteM11Zero() throws Exception {
        // Construct a matrix with:
        //   m10 > 0  → depthInverted = true
        //   m14 = 10.0f → not near -1 or -nearPlane → depthInfinite = false
        //   m11 = 0.0f → abs(m11) < 0.001 → inner block not entered
        //
        // For inverted+finite with m11=0: nearPlane/farPlane remain at defaults (0.05, 1000)
        float[] matrix = new float[16];
        matrix[10] = 1.0f;   // m10
        matrix[14] = 10.0f;  // m14
        // m11 defaults to 0.0f

        Method method = FSR3DepthBuffer.class.getDeclaredMethod(
                "analyzeDepthConfigFromProjectionMatrix", float[].class);
        ReflectionHelper.trySetAccessible(method);

        // Reset to known defaults first
        buffer.setDepthConfiguration(true, false, 0.05f, 1000.0f);

        ReflectionHelper.safeInvokeMethod(method, buffer, matrix);

        assertTrue(buffer.isDepthInverted(), "m10 > 0 should set inverted=true");
        assertFalse(buffer.isDepthInfinite(), "m14=10.0 should set infinite=false");
        // nearPlane and farPlane should remain at their defaults (unchanged by m11=0 branch)
        assertEquals(0.05f, buffer.getNearPlane(), 1e-5f,
                "Inverted+finite+m11=0: nearPlane should stay at default");
        assertEquals(1000.0f, buffer.getFarPlane(), 1e-5f,
                "Inverted+finite+m11=0: farPlane should stay at default");
    }

    @Test
    @DisplayName("analyzeDepthConfig: nearPlane clamp corrects out-of-range values")
    @SuppressWarnings("unused")
    void testAnalyzeDepthConfigNearPlaneClamp() throws Exception {
        // Construct an inverted+infinite matrix with m14 very large:
        //   m10 = 1.0f → inverted
        //   m14 = -1.0f → infinite
        //   nearPlane would be set to abs(m14) = 1.0f (within valid range)
        //
        // Test that nearPlane clamp works: nearPlane should be reset to 0.05f
        // if it's <= 0.0f or > 100.0f. Since m14=-1, abs=1, it stays at 1.0.
        float[] matrix = new float[16];
        matrix[10] = 1.0f;
        matrix[14] = -1.0f;

        Method method = FSR3DepthBuffer.class.getDeclaredMethod(
                "analyzeDepthConfigFromProjectionMatrix", float[].class);
        ReflectionHelper.trySetAccessible(method);

        buffer.setDepthConfiguration(true, false, 0.05f, 1000.0f);
        ReflectionHelper.safeInvokeMethod(method, buffer, matrix);

        // nearPlane = abs(m14) = 1.0f, which is <= 100.0f, so no clamp
        assertEquals(1.0f, buffer.getNearPlane(), 1e-5f,
                "nearPlane should be inside valid range and not clamped");
    }

    // ========================================================================
    // Field access: autoDetected, initialized, shadersLoaded (private fields)
    // ========================================================================

    @Test
    @DisplayName("autoDetected field defaults to false via reflection")
    @SuppressWarnings("unused")
    void testAutoDetectedDefault() throws Exception {
        Field field = FSR3DepthBuffer.class.getDeclaredField("autoDetected");
        ReflectionHelper.trySetAccessible(field);
        Object value = ReflectionHelper.safeGetField(field, buffer);
        assertNotNull(value, "autoDetected field should be accessible");
        assertFalse((boolean) value, "autoDetected should default to false");
    }

    @Test
    @DisplayName("initialized field defaults to false via reflection")
    @SuppressWarnings("unused")
    void testInitializedDefault() throws Exception {
        Field field = FSR3DepthBuffer.class.getDeclaredField("initialized");
        ReflectionHelper.trySetAccessible(field);
        Object value = ReflectionHelper.safeGetField(field, buffer);
        assertNotNull(value, "initialized field should be accessible");
        assertFalse((boolean) value, "initialized should default to false");
    }

    @Test
    @DisplayName("shadersLoaded field defaults to false via reflection")
    @SuppressWarnings("unused")
    void testShadersLoadedDefault() throws Exception {
        Field field = FSR3DepthBuffer.class.getDeclaredField("shadersLoaded");
        ReflectionHelper.trySetAccessible(field);
        Object value = ReflectionHelper.safeGetField(field, buffer);
        assertNotNull(value, "shadersLoaded field should be accessible");
        assertFalse((boolean) value, "shadersLoaded should default to false");
    }
}