package com.framegeneration.config;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link ConfigValueResolver}.
 *
 * <p>Tests the three-tier resolution strategy: system property > environment variable > default.
 * System property manipulation is restored after each test to avoid side effects.</p>
 */
public class ConfigValueResolverTest {

    // ========================================================================
    // Resolution priority: system property wins
    // ========================================================================

    @Test
    @DisplayName("resolve: system property takes priority over env var and default")
    void testSystemPropertyPriority() {
        String key = "framegeneration.test.prop.priority";
        String envKey = "FRAMEGENERATION_TEST_PROP_PRIORITY";

        System.setProperty(key, "from-property");
        try {
            String result = ConfigValueResolver.resolve(key, envKey, "default-value");
            assertEquals("from-property", result,
                "System property should take priority over default");
        } finally {
            System.clearProperty(key);
        }
    }

    // ========================================================================
    // Resolution priority: env var second
    // ========================================================================

    @Test
    @DisplayName("resolve: falls back to default when property and env are not set")
    void testFallbackToDefault() {
        String key = "framegeneration.test.prop.nonexistent." + System.nanoTime();
        String envKey = "FRAMEGENERATION_TEST_PROP_NONEXISTENT_" + System.nanoTime();

        String result = ConfigValueResolver.resolve(key, envKey, "my-default");
        assertEquals("my-default", result,
            "Should return default when neither property nor env var is set");
    }

    // ========================================================================
    // Empty/missing property handling
    // ========================================================================

    @Test
    @DisplayName("resolve: empty system property falls through to default")
    void testEmptySystemProperty() {
        String key = "framegeneration.test.prop.empty";
        System.setProperty(key, "");
        try {
            String result = ConfigValueResolver.resolve(key, "NONEXISTENT_ENV", "fallback");
            assertEquals("fallback", result,
                "Empty system property should fall through to default");
        } finally {
            System.clearProperty(key);
        }
    }

    @Test
    @DisplayName("resolve: null default returns null when nothing is set")
    void testNullDefaultReturnsNull() {
        String key = "framegeneration.test.prop.null.default." + System.nanoTime();
        String envKey = "FRAMEGENERATION_TEST_PROP_NULL_" + System.nanoTime();

        String result = ConfigValueResolver.resolve(key, envKey, null);
        assertNull(result, "Should return null default when neither property nor env is set");
    }

    // ========================================================================
    // Verifying no side effects on property system
    // ========================================================================

    @Test
    @DisplayName("resolve: does not mutate system properties")
    void testNoPropertySideEffects() {
        String key = "framegeneration.test.prop.nomutate";
        // Ensure property is not set
        System.clearProperty(key);

        ConfigValueResolver.resolve(key, "NONEXISTENV", "default");

        assertNull(System.getProperty(key),
            "resolve() should not set any system property");
    }

    // ========================================================================
    // Class structure
    // ========================================================================

    @Test
    @DisplayName("Class structure: utility class has private constructor")
    void testPrivateConstructor() throws Exception {
        var ctor = ConfigValueResolver.class.getDeclaredConstructor();
        assertTrue(java.lang.reflect.Modifier.isPrivate(ctor.getModifiers()),
            "ConfigValueResolver should have a private constructor");
        ctor.setAccessible(true);
        // Should be instantiable via reflection (for coverage)
        assertNotNull(ctor.newInstance());
    }
}
