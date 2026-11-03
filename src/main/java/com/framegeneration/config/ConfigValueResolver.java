package com.framegeneration.config;

/**
 * Resolves configuration values from system properties, environment variables, or defaults.
 *
 * <p>This utility is separated from {@link FSR3Constants} to keep the constants class
 * free of runtime side effects. Values that can be overridden via JVM -D flags or
 * environment variables should be resolved through this helper.</p>
 *
 * @since 1.2.1
 */
public final class ConfigValueResolver {

    private ConfigValueResolver() {
        // Utility class
    }

    /**
     * Look up a configuration value from system property first, then environment variable,
     * falling back to the supplied default.
     *
     * @param propertyKey JVM system property key (e.g., "framegeneration.fsr4.model.url")
     * @param envKey      Environment variable name (e.g., "FRAMEGENERATION_FSR4_MODEL_URL")
     * @param defaultValue Fallback value if neither is set
     * @return The resolved value
     */
    public static String resolve(String propertyKey, String envKey, String defaultValue) {
        String value = System.getProperty(propertyKey);
        if (value != null && !value.isEmpty()) {
            return value;
        }
        value = System.getenv(envKey);
        if (value != null && !value.isEmpty()) {
            return value;
        }
        return defaultValue;
    }
}
