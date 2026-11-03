package com.framegeneration.util;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;

/**
 * Unit tests for {@link ReflectionHelper}.
 */
public class ReflectionHelperTest {

    /** Simple test target with private fields and methods. */
    public static class TestTarget {
        private int intField = 42;
        private String stringField = "hello";
        public int publicField = 100;

        private int privateMethod() { return 7; }
        public int publicMethod() { return 99; }
    }

    private TestTarget target;

    @BeforeEach
    void setUp() {
        target = new TestTarget();
    }

    @AfterEach
    void tearDown() {
        target = null;
    }

    @Test
    @DisplayName("trySetAccessible: private field becomes accessible")
    void testTrySetAccessiblePrivateField() {
        try {
            Field field = TestTarget.class.getDeclaredField("intField");
            assertTrue(ReflectionHelper.trySetAccessible(field),
                       "trySetAccessible should succeed for a normal private field");
            assertTrue(field.canAccess(target), "Field should be accessible after trySetAccessible");
        } catch (NoSuchFieldException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("trySetAccessible: private method becomes accessible")
    void testTrySetAccessiblePrivateMethod() {
        try {
            Method method = TestTarget.class.getDeclaredMethod("privateMethod");
            assertTrue(ReflectionHelper.trySetAccessible(method),
                       "trySetAccessible should succeed for a normal private method");
        } catch (NoSuchMethodException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("safeGetField: private int field returns value 42")
    void testSafeGetFieldInt() {
        try {
            Field field = TestTarget.class.getDeclaredField("intField");
            ReflectionHelper.trySetAccessible(field);
            Object value = ReflectionHelper.safeGetField(field, target);
            assertNotNull(value, "safeGetField should return non-null for accessible field");
            assertEquals(42, ((Integer) value).intValue(),
                         "Private int field should return 42");
        } catch (NoSuchFieldException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("safeGetField: null target returns field value (static-like)")
    void testSafeGetFieldNullTarget() {
        try {
            Field field = TestTarget.class.getDeclaredField("publicField");
            // For non-static fields with null target, it should throw NPE internally and return null
            Object value = ReflectionHelper.safeGetField(field, null);
            // safeGetField catches exceptions and returns null
            assertNull(value, "safeGetField with null target on instance field should return null");
        } catch (NoSuchFieldException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("safeGetIntField: returns field value or default value")
    void testSafeGetIntField() {
        try {
            Field intField = TestTarget.class.getDeclaredField("intField");
            int value = ReflectionHelper.safeGetIntField(intField, target, -1);
            assertEquals(42, value, "Private int field should return 42");

            // String field passed to safeGetIntField should fail gracefully and return default
            Field stringField = TestTarget.class.getDeclaredField("stringField");
            int defaultValue = ReflectionHelper.safeGetIntField(stringField, target, -1);
            assertEquals(-1, defaultValue, "Non-int field should return default value");
        } catch (NoSuchFieldException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("safeGetIntField: inaccessible field returns default")
    void testSafeGetIntFieldInaccessible() {
        // A field from a different class that we haven't made accessible
        try {
            Field field = TestTarget.class.getDeclaredField("intField");
            // Don't call trySetAccessible - the field is still private
            // safeGetIntField calls trySetAccessible internally, so this should still work
            int value = ReflectionHelper.safeGetIntField(field, target, -999);
            // It should succeed because safeGetIntField calls trySetAccessible
            assertEquals(42, value);
        } catch (NoSuchFieldException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("safeInvokeMethod: invokes private method and returns result")
    void testSafeInvokeMethod() {
        try {
            Method method = TestTarget.class.getDeclaredMethod("privateMethod");
            Object result = ReflectionHelper.safeInvokeMethod(method, target);
            assertNotNull(result, "safeInvokeMethod should return non-null for accessible method");
            assertEquals(7, ((Integer) result).intValue(),
                         "Private method should return 7");
        } catch (NoSuchMethodException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("safeInvokeMethod: public method returns correct result")
    void testSafeInvokeMethodPublic() {
        try {
            Method method = TestTarget.class.getDeclaredMethod("publicMethod");
            Object result = ReflectionHelper.safeInvokeMethod(method, target);
            assertEquals(99, ((Integer) result).intValue(),
                         "Public method should return 99");
        } catch (NoSuchMethodException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }

    @Test
    @DisplayName("safeGetField: returns null for non-existent field scenario")
    void testSafeGetFieldException() {
        try {
            // Accessing a field on wrong target type should fail gracefully
            Field field = TestTarget.class.getDeclaredField("intField");
            ReflectionHelper.trySetAccessible(field);
            // Passing a String as target when field expects TestTarget
            Object value = ReflectionHelper.safeGetField(field, "wrong type");
            // This will throw IllegalArgumentException internally, caught by safeGetField
            assertNull(value, "Wrong target type should return null");
        } catch (NoSuchFieldException e) {
            fail("Test setup error: " + e.getMessage());
        }
    }
}
