package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Method;
import java.lang.reflect.Field;

/**
 * Unit tests for {@link FSR3Logger}.
 * Tests format logic, debug level gating, and tag prefix formatting
 * without any SLF4J/Minecraft runtime dependencies.
 */
public class FSR3LoggerTest {

    private static final String DEBUG_PROPERTY = "fsr3.debug";
    private String originalDebugValue;

    @BeforeEach
    void setUp() {
        // Save the original system property so we can restore it after each test
        originalDebugValue = System.getProperty(DEBUG_PROPERTY);
    }

    @AfterEach
    void tearDown() {
        // Restore original system property
        if (originalDebugValue != null) {
            System.setProperty(DEBUG_PROPERTY, originalDebugValue);
        } else {
            System.clearProperty(DEBUG_PROPERTY);
        }
    }

    // ========================================================================
    // Reflection helpers
    // ========================================================================

    /**
     * Invokes the private static formatMessage method with the given arguments.
     */
    private static String invokeFormatMessage(String message, Object... args) throws Exception {
        for (Method m : FSR3Logger.class.getDeclaredMethods()) {
            if (m.getName().equals("formatMessage") && m.getParameterCount() == 2) {
                m.setAccessible(true);
                return (String) m.invoke(null, message, args);
            }
        }
        throw new NoSuchMethodException("formatMessage with 2 params not found");
    }

    // ========================================================================
    // formatMessage: no placeholders
    // ========================================================================

    @Test
    @DisplayName("formatMessage: no args returns message as-is")
    void testFormatMessageNoArgs() throws Exception {
        assertEquals("simple message", invokeFormatMessage("simple message"));
    }

    @Test
    @DisplayName("formatMessage: null args returns message as-is")
    void testFormatMessageNullArgs() throws Exception {
        // The private method takes (String, Object...) so null args is just a null Object[]
        // We need to call it with the overload that has no args to hit the null/empty branch
        assertEquals("null args test", invokeFormatMessage("null args test"));
    }

    @Test
    @DisplayName("formatMessage: empty message returns empty string")
    void testFormatMessageEmpty() throws Exception {
        assertEquals("", invokeFormatMessage(""));
    }

    @Test
    @DisplayName("formatMessage: message with no placeholders returns unchanged")
    void testFormatMessageNoPlaceholders() throws Exception {
        assertEquals("Hello, world!", invokeFormatMessage("Hello, world!"));
    }

    // ========================================================================
    // formatMessage: single placeholder
    // ========================================================================

    @Test
    @DisplayName("formatMessage: single arg replaces {}")
    void testFormatMessageSingleArg() throws Exception {
        assertEquals("Value: 42", invokeFormatMessage("Value: {}", 42));
    }

    @Test
    @DisplayName("formatMessage: single string arg replaces {}")
    void testFormatMessageSingleStringArg() throws Exception {
        assertEquals("Hello, Alice", invokeFormatMessage("Hello, {}", "Alice"));
    }

    @Test
    @DisplayName("formatMessage: null arg replaces {} with \"null\"")
    void testFormatMessageNullArg() throws Exception {
        assertEquals("Value: null", invokeFormatMessage("Value: {}", new Object[]{null}));
    }

    // ========================================================================
    // formatMessage: multiple placeholders
    // ========================================================================

    @Test
    @DisplayName("formatMessage: two args replace two placeholders")
    void testFormatMessageTwoArgs() throws Exception {
        assertEquals("3 + 5 = 8", invokeFormatMessage("{} + {} = {}", 3, 5, 8));
    }

    @Test
    @DisplayName("formatMessage: mixed types in placeholders")
    void testFormatMessageMixedTypes() throws Exception {
        assertEquals("Name: Alice, Score: 95.5, Active: true",
                     invokeFormatMessage("Name: {}, Score: {}, Active: {}", "Alice", 95.5, true));
    }

    // ========================================================================
    // formatMessage: edge cases
    // ========================================================================

    @Test
    @DisplayName("formatMessage: more {} than args leaves extra as-is")
    void testFormatMessageMorePlaceholdersThanArgs() throws Exception {
        assertEquals("a b {}", invokeFormatMessage("a {} {}", "b"));
    }

    @Test
    @DisplayName("formatMessage: more args than placeholders ignores extras")
    void testFormatMessageMoreArgsThanPlaceholders() throws Exception {
        assertEquals("a b", invokeFormatMessage("a {}", "b", "c", "d"));
    }

    @Test
    @DisplayName("formatMessage: consecutive placeholders replaced correctly")
    void testFormatMessageConsecutivePlaceholders() throws Exception {
        assertEquals("abc", invokeFormatMessage("{}{}{}", "a", "b", "c"));
    }

    @Test
    @DisplayName("formatMessage: placeholder at start and end of string")
    void testFormatMessagePlaceholderAtEdges() throws Exception {
        assertEquals("start-end", invokeFormatMessage("{}-{}", "start", "end"));
    }

    @Test
    @DisplayName("formatMessage: braces in message without placeholder are preserved")
    void testFormatMessageBracesWithoutPlaceholder() throws Exception {
        assertEquals("curly { braces } here", invokeFormatMessage("curly { braces } here"));
    }

    // ========================================================================
    // isDebugEnabled
    // ========================================================================

    @Test
    @DisplayName("isDebugEnabled: default returns false")
    void testIsDebugEnabledDefault() {
        // Ensure the property is not set
        System.clearProperty(DEBUG_PROPERTY);
        assertFalse(FSR3Logger.isDebugEnabled(), "isDebugEnabled should return false by default");
    }

    @Test
    @DisplayName("isDebugEnabled: set to true returns true")
    void testIsDebugEnabledTrue() {
        System.setProperty(DEBUG_PROPERTY, "true");
        assertTrue(FSR3Logger.isDebugEnabled(), "isDebugEnabled should return true when fsr3.debug=true");
    }

    @Test
    @DisplayName("isDebugEnabled: set to false returns false")
    void testIsDebugEnabledFalse() {
        System.setProperty(DEBUG_PROPERTY, "false");
        assertFalse(FSR3Logger.isDebugEnabled(), "isDebugEnabled should return false when fsr3.debug=false");
    }

    @Test
    @DisplayName("isDebugEnabled: case-insensitive \"TRUE\"")
    void testIsDebugEnabledCaseInsensitive() {
        System.setProperty(DEBUG_PROPERTY, "TRUE");
        assertTrue(FSR3Logger.isDebugEnabled(), "isDebugEnabled should be case-insensitive for TRUE");
    }

    // ========================================================================
    // Tag prefix formatting
    // ========================================================================

    @Test
    @DisplayName("formatMessage: message with tag-like prefix is not affected")
    void testFormatMessageWithTag() throws Exception {
        // The formatMessage method doesn't add the tag itself,
        // but it should handle messages that look like they have a tag prefix
        assertEquals("[FSR3] test", invokeFormatMessage("[FSR3] test"));
    }

    @Test
    @DisplayName("formatMessage: [] characters in message are preserved")
    void testFormatMessageSquareBrackets() throws Exception {
        assertEquals("Value: [42]", invokeFormatMessage("Value: [{}]", 42));
    }

    // ========================================================================
    // Tag prefix constant and DEBUG flag via reflection
    // ========================================================================

    @Test
    @DisplayName("TAG constant: has correct format")
    void testTagConstant() throws Exception {
        Field tagField = FSR3Logger.class.getDeclaredField("TAG");
        tagField.setAccessible(true);
        String tag = (String) tagField.get(null);
        assertEquals("[FSR3]", tag, "TAG constant should be [FSR3]");
    }

    @Test
    @DisplayName("DEBUG flag: reflects system property correctly when set to true")
    void testDebugFlagReflectsSystemProperty() {
        System.setProperty(DEBUG_PROPERTY, "true");
        assertTrue(FSR3Logger.isDebugEnabled(),
            "isDebugEnabled should be true when system property is set");
    }

    @Test
    @DisplayName("DEBUG flag: reflects system property correctly when set to false")
    void testDebugFlagFalse() {
        System.clearProperty(DEBUG_PROPERTY);
        assertFalse(FSR3Logger.isDebugEnabled(),
            "isDebugEnabled should be false when system property is not set");
    }
}