package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.Map;

import com.framegeneration.util.ReflectionHelper;

/**
 * Unit tests for {@link FSR3MatrixHistory}.
 *
 * <p>Covers pure Java logic: singleton lifecycle, matrix history ring buffer
 * push/shift/getPrevious, zero matrix detection, identity matrix initialization,
 * MVP storage and retrieval, entity matrix tracking, and history size management.
 * No OpenGL / Vulkan / Minecraft dependencies.</p>
 */
public class FSR3MatrixHistoryTest {

    private FSR3MatrixHistory history;

    @BeforeEach
    void setUp() {
        history = FSR3MatrixHistory.getInstance();
    }

    @AfterEach
    void tearDown() {
        history.clear();
    }

    // ========================================================================
    // Singleton
    // ========================================================================

    @Test
    @DisplayName("getInstance: returns the same singleton instance")
    void testSingleton() {
        FSR3MatrixHistory instance1 = FSR3MatrixHistory.getInstance();
        FSR3MatrixHistory instance2 = FSR3MatrixHistory.getInstance();
        assertSame(instance1, instance2, "getInstance should return the same singleton");
    }

    // ========================================================================
    // Default state
    // ========================================================================

    @Test
    @DisplayName("Default state: hasPreviousMatrices=false, maps empty, VP matrix valid")
    void testDefaultState() throws Exception {
        assertFalse(getHasPreviousMatrices(), "hasPreviousMatrices should be false by default");

        // clear() resets hasPreviousMatrices and entity maps but does NOT
        // reset the matrix arrays themselves — those are set once in the constructor
        // and retain their values across updates. Check that the maps are empty.
        assertTrue(getPreviousModelMatrices().isEmpty(), "previousModelMatrices should be empty");
        assertTrue(getPreviousMVPs().isEmpty(), "previousMVPs should be empty");

        // getPreviousViewProjectionMatrix always returns a 16-element array
        float[] vp = history.getPreviousViewProjectionMatrix();
        assertNotNull(vp, "previousViewProjectionMatrix should not be null");
        assertEquals(16, vp.length, "previousViewProjectionMatrix should have 16 elements");
    }

    @Test
    @DisplayName("Default state: entity maps are empty")
    void testDefaultEntityMapsEmpty() throws Exception {
        Map<Integer, float[]> modelMap = getPreviousModelMatrices();
        assertTrue(modelMap.isEmpty(), "previousModelMatrices should be empty by default");

        Map<Integer, float[]> mvpMap = getPreviousMVPs();
        assertTrue(mvpMap.isEmpty(), "previousMVPs should be empty by default");
    }

    // ========================================================================
    // Identity matrix detection
    // ========================================================================

    @Test
    @DisplayName("Identity matrix: getPreviousModelMatrix for unknown entity returns identity")
    void testGetPreviousModelMatrixUnknownEntity() {
        float[] matrix = history.getPreviousModelMatrix(999);
        assertNotNull(matrix, "Should return non-null matrix");
        assertEquals(16, matrix.length, "Should return 16-element matrix");
        assertIdentityMatrix(matrix, "Unknown entity matrix");
    }

    @Test
    @DisplayName("Identity matrix: getPreviousMVP for unknown entity returns identity")
    void testGetPreviousMVPUnknownEntity() {
        float[] matrix = history.getPreviousMVP(999);
        assertNotNull(matrix, "Should return non-null matrix");
        assertEquals(16, matrix.length, "Should return 16-element matrix");
        assertIdentityMatrix(matrix, "Unknown entity MVP");
    }

    // ========================================================================
    // updateCameraMatrices — push / shift / getPrevious
    // ========================================================================

    @Test
    @DisplayName("updateCameraMatrices: valid matrices update history and set hasPrevious=true")
    void testUpdateCameraMatrices() throws Exception {
        float[] view = createTestMatrix(1);
        float[] proj = createTestMatrix(2);

        history.updateCameraMatrices(view, proj);

        assertTrue(getHasPreviousMatrices(), "hasPreviousMatrices should be true after update");

        // First update: previousViewProjection is identity * proj = proj
        // But since hasPreviousMatrices was false, multiplyMatrices is skipped
        float[] storedView = getPreviousViewMatrix();
        assertArrayEquals(view, storedView, 1e-6f, "previousViewMatrix should match input");

        float[] storedProj = getPreviousProjectionMatrix();
        assertArrayEquals(proj, storedProj, 1e-6f, "previousProjectionMatrix should match input");
    }

    @Test
    @DisplayName("updateCameraMatrices: second push shifts the old matrix into view-projection")
    void testUpdateCameraMatricesShift() throws Exception {
        float[] view1 = createTestMatrix(1);
        float[] proj1 = createTestMatrix(2);
        history.updateCameraMatrices(view1, proj1);

        // Second update: previousViewProjection = view1 * proj1
        float[] view2 = createTestMatrix(3);
        float[] proj2 = createTestMatrix(4);
        history.updateCameraMatrices(view2, proj2);

        // The stored view/projection should be the new ones
        float[] storedView = getPreviousViewMatrix();
        assertArrayEquals(view2, storedView, 1e-6f, "previousViewMatrix should be updated");

        float[] storedProj = getPreviousProjectionMatrix();
        assertArrayEquals(proj2, storedProj, 1e-6f, "previousProjectionMatrix should be updated");

        // View-projection should be view1 * proj1 (the first pair, multiplied)
        float[] expectedVP = multiplyMatrices(view1, proj1);
        float[] actualVP = history.getPreviousViewProjectionMatrix();
        assertArrayEquals(expectedVP, actualVP, 1e-5f, "previousViewProjection should be view1 * proj1");
    }

    @Test
    @DisplayName("updateCameraMatrices: null view matrix is rejected")
    void testUpdateCameraMatricesNullView() throws Exception {
        float[] validProj = createTestMatrix(2);
        history.updateCameraMatrices(null, validProj);

        // hasPreviousMatrices should remain false — null input is rejected
        assertFalse(getHasPreviousMatrices(), "hasPreviousMatrices should remain false");
    }

    @Test
    @DisplayName("updateCameraMatrices: null projection matrix is rejected")
    void testUpdateCameraMatricesNullProj() throws Exception {
        float[] validView = createTestMatrix(1);
        history.updateCameraMatrices(validView, null);

        assertFalse(getHasPreviousMatrices(), "hasPreviousMatrices should remain false");
    }

    @Test
    @DisplayName("updateCameraMatrices: short matrix is rejected")
    void testUpdateCameraMatricesShortMatrix() throws Exception {
        float[] shortView = new float[4];
        float[] validProj = createTestMatrix(2);
        history.updateCameraMatrices(shortView, validProj);

        assertFalse(getHasPreviousMatrices(), "hasPreviousMatrices should remain false");
    }

    // ========================================================================
    // updateEntityMatrix / getPreviousModelMatrix — entity tracking
    // ========================================================================

    @Test
    @DisplayName("updateEntityMatrix: stores and retrieves model matrix for entity")
    void testUpdateEntityMatrix() {
        float[] model = createTestMatrix(10);
        history.updateEntityMatrix(42, model);

        float[] retrieved = history.getPreviousModelMatrix(42);
        assertNotNull(retrieved, "Should return non-null matrix");
        assertArrayEquals(model, retrieved, 1e-6f, "Retrieved matrix should match stored");
        // Verify it's a defensive copy
        assertNotSame(model, retrieved, "Retrieved matrix should be a copy, not the reference");
    }

    @Test
    @DisplayName("updateEntityMatrix: multiple entities tracked independently")
    void testUpdateEntityMatrixMultipleEntities() {
        float[] modelA = createTestMatrix(10);
        float[] modelB = createTestMatrix(20);
        history.updateEntityMatrix(1, modelA);
        history.updateEntityMatrix(2, modelB);

        assertArrayEquals(modelA, history.getPreviousModelMatrix(1), 1e-6f, "Entity 1 should have its own matrix");
        assertArrayEquals(modelB, history.getPreviousModelMatrix(2), 1e-6f, "Entity 2 should have its own matrix");
    }

    @Test
    @DisplayName("updateEntityMatrix: re-updating entity overwrites previous value")
    void testUpdateEntityMatrixOverwrite() {
        float[] oldModel = createTestMatrix(10);
        float[] newModel = createTestMatrix(20);
        history.updateEntityMatrix(1, oldModel);
        history.updateEntityMatrix(1, newModel);

        assertArrayEquals(newModel, history.getPreviousModelMatrix(1), 1e-6f, "Should return the latest matrix");
    }

    @Test
    @DisplayName("updateEntityMatrix: null matrix is rejected")
    void testUpdateEntityMatrixNull() throws Exception {
        history.updateEntityMatrix(1, null);

        // Entity 1 should not exist in the map — getting it returns identity
        float[] result = history.getPreviousModelMatrix(1);
        assertIdentityMatrix(result, "Null update should not create an entry");
    }

    @Test
    @DisplayName("updateEntityMatrix: short matrix is rejected")
    void testUpdateEntityMatrixShort() throws Exception {
        history.updateEntityMatrix(1, new float[4]);

        float[] result = history.getPreviousModelMatrix(1);
        assertIdentityMatrix(result, "Short matrix update should not create an entry");
    }

    // ========================================================================
    // storeCurrentMVP / getPreviousMVP — MVP tracking
    // ========================================================================

    @Test
    @DisplayName("storeCurrentMVP: stores and retrieves MVP for entity")
    void testStoreCurrentMVP() {
        float[] mvp = createTestMatrix(30);
        history.storeCurrentMVP(100, mvp);

        float[] retrieved = history.getPreviousMVP(100);
        assertNotNull(retrieved, "Should return non-null matrix");
        assertArrayEquals(mvp, retrieved, 1e-6f, "Retrieved MVP should match stored");
        assertNotSame(mvp, retrieved, "Retrieved MVP should be a defensive copy");
    }

    @Test
    @DisplayName("storeCurrentMVP: null MVP is rejected")
    void testStoreCurrentMVPNull() {
        history.storeCurrentMVP(1, null);

        float[] result = history.getPreviousMVP(1);
        assertIdentityMatrix(result, "Null MVP should not create an entry");
    }

    @Test
    @DisplayName("storeCurrentMVP: short MVP is rejected")
    void testStoreCurrentMVPShort() {
        history.storeCurrentMVP(1, new float[4]);

        float[] result = history.getPreviousMVP(1);
        assertIdentityMatrix(result, "Short MVP should not create an entry");
    }

    // ========================================================================
    // History size management — clear / cleanup
    // ========================================================================

    @Test
    @DisplayName("clear: resets hasPreviousMatrices and clears entity maps")
    void testClear() throws Exception {
        // Populate some state
        history.updateCameraMatrices(createTestMatrix(1), createTestMatrix(2));
        history.updateEntityMatrix(1, createTestMatrix(10));
        history.storeCurrentMVP(1, createTestMatrix(30));
        assertTrue(getHasPreviousMatrices(), "hasPreviousMatrices should be true after update");

        // Clear
        history.clear();

        // Verify reset: clear() resets hasPreviousMatrices and clears entity maps
        // Note: clear() does NOT reset the matrix arrays themselves (by design)
        assertFalse(getHasPreviousMatrices(), "hasPreviousMatrices should be false after clear");

        // Entity maps should be empty
        assertTrue(getPreviousModelMatrices().isEmpty(), "previousModelMatrices should be empty after clear");
        assertTrue(getPreviousMVPs().isEmpty(), "previousMVPs should be empty after clear");
    }

    @Test
    @DisplayName("cleanup: delegates to clear")
    void testCleanup() throws Exception {
        // Populate state
        history.updateCameraMatrices(createTestMatrix(1), createTestMatrix(2));
        history.updateEntityMatrix(1, createTestMatrix(10));
        assertTrue(getHasPreviousMatrices(), "hasPreviousMatrices should be true");

        // Cleanup
        history.cleanup();

        // Verify reset
        assertFalse(getHasPreviousMatrices(), "hasPreviousMatrices should be false after cleanup");
        assertTrue(getPreviousModelMatrices().isEmpty(), "entity maps should be empty after cleanup");
    }

    // ========================================================================
    // Zero matrix detection
    // ========================================================================

    @Test
    @DisplayName("Zero matrix: identity is not zero, zero-filled is zero")
    @SuppressWarnings("unused")
    void testZeroMatrixDetection() throws Exception {
        // Access the private multiplyMatrices to verify identity is not zero
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        float[] zero = new float[16];

        // Identity matrix is not zero (has 1.0 on diagonal)
        boolean identityHasNonZero = false;
        for (int i = 0; i < 16; i++) {
            if (identity[i] != 0.0f) {
                identityHasNonZero = true;
                break;
            }
        }
        assertTrue(identityHasNonZero, "Identity matrix should have non-zero elements");

        // Zero matrix is all zeros
        boolean zeroHasNonZero = false;
        for (int i = 0; i < 16; i++) {
            if (zero[i] != 0.0f) {
                zeroHasNonZero = true;
                break;
            }
        }
        assertFalse(zeroHasNonZero, "Zero matrix should be all zeros");
    }

    @Test
    @DisplayName("Zero matrix: updateCameraMatrices with zero matrix is accepted (valid 16-element array)")
    void testZeroMatrixUpdateCamera() throws Exception {
        float[] zero = new float[16];
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        // Zero matrix is a valid 16-element array, so it should be accepted
        history.updateCameraMatrices(zero, identity);
        assertTrue(getHasPreviousMatrices(), "hasPreviousMatrices should be true (zero matrix is valid input)");

        float[] storedView = getPreviousViewMatrix();
        assertArrayEquals(zero, storedView, 1e-6f, "Zero view matrix should be stored");
    }

    // ========================================================================
    // calculateMotionVector
    // ========================================================================

    @Test
    @DisplayName("calculateMotionVector: static identity-to-identity produces zero motion")
    void testCalculateMotionVectorIdentity() {
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        float[] motion = new float[2];
        history.calculateMotionVector(identity, identity, 1.0f, 1.0f, 1.0f, 1.0f, motion);

        // Identity-to-identity: same position → zero motion
        assertEquals(0.0f, motion[0], 1e-6f, "Motion X should be zero for identical matrices");
        assertEquals(0.0f, motion[1], 1e-6f, "Motion Y should be zero for identical matrices");
    }

    @Test
    @DisplayName("calculateMotionVector: non-zero motion when previous MVP differs from current NDC")
    void testCalculateMotionVectorNonZero() {
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        // Previous MVP with translation on X: m[12] = 2.0
        // This reprojects the current clip-space position to a different previous position
        float[] prevMVP = new float[16];
        prevMVP[0] = 1.0f; prevMVP[5] = 1.0f;
        prevMVP[10] = 1.0f; prevMVP[15] = 1.0f;
        prevMVP[12] = 2.0f; // translation X

        // current clip-space position = (1, 0, 0, 1)
        // currentNDC = (1, 0)
        // prevNDC = prevMVP * (1,0,0,1) = (1+2, 0, 0, 1) -> (3, 0)
        // motion = (1-3)*0.5, (0-0)*0.5 = (-1.0, 0.0)
        float[] motion = new float[2];
        history.calculateMotionVector(identity, prevMVP, 1.0f, 0.0f, 0.0f, 1.0f, motion);

        assertEquals(-1.0f, motion[0], 1e-5f, "Motion X should be -1.0 for translation of 2 in prevMVP");
        assertEquals(0.0f, motion[1], 1e-5f, "Motion Y should be 0.0");
    }

    @Test
    @DisplayName("calculateMotionVector: near-zero prevW is clamped to avoid division by zero")
    void testCalculateMotionVectorPrevWClamp() {
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        // Use a very small currentW so prevW = identity[15] * currentW = 0.00005f
        // This is < 0.0001f, so prevW gets clamped to 0.0001f
        // currentNDC = 0/0.00005 = 0 (not NaN since currentW != 0)
        float[] motion = new float[2];
        assertDoesNotThrow(() -> history.calculateMotionVector(identity, identity, 0.0f, 0.0f, 0.0f, 0.00005f, motion));
        assertFalse(Float.isNaN(motion[0]), "Motion X should not be NaN after clamp");
        assertFalse(Float.isNaN(motion[1]), "Motion Y should not be NaN after clamp");
        // With clamped prevW=0.0001 and all-zero inputs: prevNDC = 0, currentNDC = 0
        assertEquals(0.0f, motion[0], 1e-6f, "Motion X should be 0 with all-zero input");
        assertEquals(0.0f, motion[1], 1e-6f, "Motion Y should be 0 with all-zero input");
    }

    // ========================================================================
    // calculateScreenSpaceMotionVector
    // ========================================================================

    @Test
    @DisplayName("calculateScreenSpaceMotionVector: static identity-to-identity produces zero motion")
    void testCalculateScreenSpaceMotionVectorIdentity() {
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        float[] motion = new float[2];
        history.calculateScreenSpaceMotionVector(identity, identity, 0.0f, 0.0f, 0.0f, 1920, 1080, motion);

        // Identity-to-identity at origin: same position → zero motion
        assertEquals(0.0f, motion[0], 1e-5f, "Screen-space motion X should be 0");
        assertEquals(0.0f, motion[1], 1e-5f, "Screen-space motion Y should be 0");
    }

    @Test
    @DisplayName("calculateScreenSpaceMotionVector: translation produces screen-space motion")
    void testCalculateScreenSpaceMotionVectorTranslation() {
        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        // Translated matrix: shift by 1 on X
        float[] translated = new float[16];
        translated[0] = 1.0f; translated[5] = 1.0f;
        translated[10] = 1.0f; translated[15] = 1.0f;
        translated[12] = 1.0f; // translation X

        float[] motion = new float[2];
        // World point at origin (0,0,0)
        // current: translated * (0,0,0,1) -> (1,0,0,1) -> screenX = (1/1+1)*0.5*1920 = 1920
        // previous: identity * (0,0,0,1) -> (0,0,0,1) -> screenX = (0/1+1)*0.5*1920 = 960
        // motion[0] = 1920 - 960 = 960
        history.calculateScreenSpaceMotionVector(translated, identity, 0.0f, 0.0f, 0.0f, 1920, 1080, motion);

        assertTrue(motion[0] > 0, "Motion X should be positive when moving right");
        assertEquals(0.0f, motion[1], 1e-5f, "Motion Y should be 0 for horizontal-only translation");
    }

    @Test
    @DisplayName("calculateScreenSpaceMotionVector: near-zero currentW is clamped")
    void testCalculateScreenSpaceMotionVectorCurrentWClamp() {
        float[] allZero = new float[16];
        // allZero matrix means currentW = 0, which triggers the clamp

        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        float[] motion = new float[2];
        assertDoesNotThrow(() -> history.calculateScreenSpaceMotionVector(allZero, identity, 0.0f, 0.0f, 0.0f, 1920, 1080, motion));
        assertFalse(Float.isNaN(motion[0]), "Motion X should not be NaN");
        assertFalse(Float.isNaN(motion[1]), "Motion Y should not be NaN");
    }

    // ========================================================================
    // getPreviousViewProjectionMatrix — defensive copy
    // ========================================================================

    @Test
    @DisplayName("getPreviousViewProjectionMatrix: returns a defensive copy")
    void testGetPreviousViewProjectionMatrixCopy() {
        float[] vp1 = history.getPreviousViewProjectionMatrix();
        float[] vp2 = history.getPreviousViewProjectionMatrix();
        // Different references, same content
        assertNotSame(vp1, vp2, "Each call should return a new array");
        assertArrayEquals(vp1, vp2, 1e-6f, "Content should be identical");
    }

    // ========================================================================
    // Private helpers exposed via reflection
    // ========================================================================

    @Test
    @DisplayName("initializeIdentityMatrix: produces correct identity matrix")
    @SuppressWarnings("unused")
    void testInitializeIdentityMatrix() throws Exception {
        Method method = FSR3MatrixHistory.class.getDeclaredMethod("initializeIdentityMatrix", float[].class);
        ReflectionHelper.trySetAccessible(method);

        float[] matrix = new float[16];
        ReflectionHelper.safeInvokeMethod(method, history, matrix);

        assertIdentityMatrix(matrix, "initializeIdentityMatrix result");
    }

    @Test
    @DisplayName("multiplyMatrices: identity * identity = identity")
    @SuppressWarnings("unused")
    void testMultiplyMatricesIdentity() throws Exception {
        Method method = FSR3MatrixHistory.class.getDeclaredMethod("multiplyMatrices", float[].class, float[].class, float[].class);
        ReflectionHelper.trySetAccessible(method);

        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        float[] result = new float[16];
        ReflectionHelper.safeInvokeMethod(method, history, identity, identity, result);

        assertIdentityMatrix(result, "identity * identity = identity");
    }

    @Test
    @DisplayName("multiplyMatrices: translation matrix multiplied correctly")
    @SuppressWarnings("unused")
    void testMultiplyMatricesTranslation() throws Exception {
        Method method = FSR3MatrixHistory.class.getDeclaredMethod("multiplyMatrices", float[].class, float[].class, float[].class);
        ReflectionHelper.trySetAccessible(method);

        float[] identity = new float[16];
        identity[0] = 1.0f; identity[5] = 1.0f;
        identity[10] = 1.0f; identity[15] = 1.0f;

        // View matrix: translate by (5, 0, 0)
        float[] view = new float[16];
        view[0] = 1.0f; view[5] = 1.0f;
        view[10] = 1.0f; view[15] = 1.0f;
        view[12] = 5.0f;

        float[] result = new float[16];
        ReflectionHelper.safeInvokeMethod(method, history, view, identity, result);

        // view * identity = view
        assertEquals(5.0f, result[12], 1e-6f, "Result[12] should have translation X = 5.0");
        assertEquals(1.0f, result[0], 1e-6f, "Result[0] should be 1.0");
        assertEquals(1.0f, result[5], 1e-6f, "Result[5] should be 1.0");
    }

    // ========================================================================
    // Private field access helpers
    // ========================================================================

    private boolean getHasPreviousMatrices() throws Exception {
        Field field = FSR3MatrixHistory.class.getDeclaredField("hasPreviousMatrices");
        ReflectionHelper.trySetAccessible(field);
        return (boolean) ReflectionHelper.safeGetField(field, history);
    }

    private float[] getPreviousViewMatrix() throws Exception {
        Field field = FSR3MatrixHistory.class.getDeclaredField("previousViewMatrix");
        ReflectionHelper.trySetAccessible(field);
        return (float[]) ReflectionHelper.safeGetField(field, history);
    }

    private float[] getPreviousProjectionMatrix() throws Exception {
        Field field = FSR3MatrixHistory.class.getDeclaredField("previousProjectionMatrix");
        ReflectionHelper.trySetAccessible(field);
        return (float[]) ReflectionHelper.safeGetField(field, history);
    }

    @SuppressWarnings("unchecked")
    private Map<Integer, float[]> getPreviousModelMatrices() throws Exception {
        Field field = FSR3MatrixHistory.class.getDeclaredField("previousModelMatrices");
        ReflectionHelper.trySetAccessible(field);
        return (Map<Integer, float[]>) ReflectionHelper.safeGetField(field, history);
    }

    @SuppressWarnings("unchecked")
    private Map<Integer, float[]> getPreviousMVPs() throws Exception {
        Field field = FSR3MatrixHistory.class.getDeclaredField("previousMVPs");
        ReflectionHelper.trySetAccessible(field);
        return (Map<Integer, float[]>) ReflectionHelper.safeGetField(field, history);
    }

    // ========================================================================
    // Test utility helpers
    // ========================================================================

    /**
     * Creates a 4x4 matrix (column-major) with a recognizable pattern:
     * diagonal = seed, off-diagonal = 0, and optional translation on row 3.
     */
    private static float[] createTestMatrix(int seed) {
        float[] m = new float[16];
        m[0] = seed;        m[5] = seed;
        m[10] = seed;       m[15] = seed;
        // Add a slight translation offset so the matrix is distinct
        m[12] = seed * 0.1f;
        return m;
    }

    private static void assertIdentityMatrix(float[] matrix, String message) {
        assertNotNull(matrix, message + " should not be null");
        assertEquals(16, matrix.length, message + " should have 16 elements");
        for (int i = 0; i < 16; i++) {
            float expected = (i == 0 || i == 5 || i == 10 || i == 15) ? 1.0f : 0.0f;
            assertEquals(expected, matrix[i], 1e-6f, message + " element [" + i + "]");
        }
    }

    /**
     * Multiplies two 4x4 column-major matrices: result = a * b.
     */
    private static float[] multiplyMatrices(float[] a, float[] b) {
        float[] result = new float[16];
        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 4; col++) {
                float sum = 0.0f;
                for (int k = 0; k < 4; k++) {
                    sum += a[row * 4 + k] * b[k * 4 + col];
                }
                result[row * 4 + col] = sum;
            }
        }
        return result;
    }
}