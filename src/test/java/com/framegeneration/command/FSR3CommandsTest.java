package com.framegeneration.command;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Method;

/**
 * Unit tests for {@link FSR3Commands} utility methods.
 * Tests pure static helper methods via reflection — no Minecraft/Forge runtime required.
 */
public class FSR3CommandsTest {

    // ========================================================================
    // Reflection helpers
    // ========================================================================

    /**
     * Invokes a private static method by name + argument count.
     * This avoids NPE from null args that {@code Class<?>[]} resolution would trigger.
     */
    private static Object invokePrivateStatic(String methodName, Object... args) throws Exception {
        for (Method m : FSR3Commands.class.getDeclaredMethods()) {
            if (m.getName().equals(methodName) && m.getParameterCount() == args.length) {
                m.setAccessible(true);
                return m.invoke(null, args);
            }
        }
        throw new NoSuchMethodException("No private static method: " + methodName + " with " + args.length + " args");
    }

    // ========================================================================
    // yesNo
    // ========================================================================

    @Test
    @DisplayName("yesNo: true returns \"yes\"")
    void testYesNoTrue() throws Exception {
        assertEquals("yes", invokePrivateStatic("yesNo", true));
    }

    @Test
    @DisplayName("yesNo: false returns \"no\"")
    void testYesNoFalse() throws Exception {
        assertEquals("no", invokePrivateStatic("yesNo", false));
    }

    // ========================================================================
    // safeString
    // ========================================================================

    @Test
    @DisplayName("safeString: null returns fallback")
    void testSafeStringNull() throws Exception {
        assertEquals("fallback", invokePrivateStatic("safeString", null, "fallback"));
    }

    @Test
    @DisplayName("safeString: empty string returns fallback")
    void testSafeStringEmpty() throws Exception {
        assertEquals("fallback", invokePrivateStatic("safeString", "", "fallback"));
    }

    @Test
    @DisplayName("safeString: blank string returns fallback")
    void testSafeStringBlank() throws Exception {
        assertEquals("fallback", invokePrivateStatic("safeString", "   ", "fallback"));
    }

    @Test
    @DisplayName("safeString: non-blank value returned as-is")
    void testSafeStringValid() throws Exception {
        assertEquals("hello", invokePrivateStatic("safeString", "hello", "fallback"));
    }

    @Test
    @DisplayName("safeString: value with surrounding spaces returned as-is")
    void testSafeStringWithSpaces() throws Exception {
        assertEquals(" a ", invokePrivateStatic("safeString", " a ", "fallback"));
    }

    // ========================================================================
    // formatSupportedVersions
    // ========================================================================

    @Test
    @DisplayName("formatSupportedVersions: all true formats all four")
    void testFormatSupportedVersionsAllTrue() throws Exception {
        boolean[] supported = {true, true, true, true};
        String result = (String) invokePrivateStatic("formatSupportedVersions", (Object) supported);
        assertEquals("FSR1, FSR2, FSR3, FSR4", result);
    }

    @Test
    @DisplayName("formatSupportedVersions: mixed selection")
    void testFormatSupportedVersionsMixed() throws Exception {
        boolean[] supported = {true, false, true, false};
        String result = (String) invokePrivateStatic("formatSupportedVersions", (Object) supported);
        assertEquals("FSR1, FSR3", result);
    }

    @Test
    @DisplayName("formatSupportedVersions: only FSR4")
    void testFormatSupportedVersionsSingle() throws Exception {
        boolean[] supported = {false, false, false, true};
        String result = (String) invokePrivateStatic("formatSupportedVersions", (Object) supported);
        assertEquals("FSR4", result);
    }

    @Test
    @DisplayName("formatSupportedVersions: none supported returns \"none\"")
    void testFormatSupportedVersionsNone() throws Exception {
        boolean[] supported = {false, false, false, false};
        String result = (String) invokePrivateStatic("formatSupportedVersions", (Object) supported);
        assertEquals("none", result);
    }

    @Test
    @DisplayName("formatSupportedVersions: shorter array only uses available entries")
    void testFormatSupportedVersionsShortArray() throws Exception {
        boolean[] supported = {true, true};
        String result = (String) invokePrivateStatic("formatSupportedVersions", (Object) supported);
        assertEquals("FSR1, FSR2", result);
    }

    @Test
    @DisplayName("formatSupportedVersions: empty array returns \"none\"")
    void testFormatSupportedVersionsEmptyArray() throws Exception {
        boolean[] supported = {};
        String result = (String) invokePrivateStatic("formatSupportedVersions", (Object) supported);
        assertEquals("none", result);
    }
}