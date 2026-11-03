package com.framegeneration.util;

import java.lang.reflect.AccessibleObject;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;

/**
 * Utility for safe reflection access with Java 16+ module system compatibility.
 * Wraps setAccessible with proper error handling for InaccessibleObjectException.
 *
 * @deprecated Since v1.2.0. All direct callers have been migrated to public API or Mixin
 *     {@link org.spongepowered.asm.mixin.gen.Accessor} interfaces. This class is kept for
 *     backward compatibility with third-party integrations and should not be used in new code.
 */
@Deprecated(since = "1.2.0")
public final class ReflectionHelper {
    private static final Logger LOGGER = LogManager.getLogger("framegeneration/ReflectionHelper");
    private static final boolean IS_JAVA_16_OR_LATER;

    static {
        int version = 8;
        try {
            String specVersion = System.getProperty("java.specification.version");
            if (specVersion != null) {
                // Handle both "1.8" and "17" formats
                if (specVersion.startsWith("1.")) {
                    version = Integer.parseInt(specVersion.substring(2));
                } else {
                    version = Integer.parseInt(specVersion.split("\\.")[0]);
                }
            }
        } catch (Exception e) {
            // Assume older version
        }
        IS_JAVA_16_OR_LATER = version >= 16;
    }

    private ReflectionHelper() {}

    /**
     * Safely make an accessible object accessible.
     * On Java 16+, catches InaccessibleObjectException and logs a warning.
     *
     * @return true if successfully made accessible
     */
    public static boolean trySetAccessible(AccessibleObject obj) {
        try {
            obj.setAccessible(true);
            return true;
        } catch (SecurityException e) {
            LOGGER.debug("SecurityException setting accessible: {}", e.getMessage());
            return false;
        } catch (RuntimeException e) {
            // InaccessibleObjectException is a subclass of RuntimeException (Java 16+)
            if (IS_JAVA_16_OR_LATER && e.getClass().getSimpleName().contains("InaccessibleObject")) {
                LOGGER.debug("Module system blocked setAccessible on {}: add --add-opens to JVM args",
                    obj instanceof Field ? ((Field) obj).toGenericString() :
                    obj instanceof Method ? ((Method) obj).toGenericString() : obj.toString());
                return false;
            }
            throw e;
        }
    }

    /**
     * Safely get a Field value, returning null on failure.
     */
    public static Object safeGetField(Field field, Object target) {
        if (!trySetAccessible(field)) return null;
        try {
            return field.get(target);
        } catch (Exception e) {
            LOGGER.debug("Failed to get field {}: {}", field.getName(), e.getMessage());
            return null;
        }
    }

    /**
     * Safely get an int Field value, returning defaultValue on failure.
     */
    public static int safeGetIntField(Field field, Object target, int defaultValue) {
        if (!trySetAccessible(field)) return defaultValue;
        try {
            return field.getInt(target);
        } catch (Exception e) {
            LOGGER.debug("Failed to get int field {}: {}", field.getName(), e.getMessage());
            return defaultValue;
        }
    }

    /**
     * Safely invoke a Method, returning null on failure.
     */
    public static Object safeInvokeMethod(Method method, Object target, Object... args) {
        if (!trySetAccessible(method)) return null;
        try {
            return method.invoke(target, args);
        } catch (Exception e) {
            LOGGER.debug("Failed to invoke method {}: {}", method.getName(), e.getMessage());
            return null;
        }
    }
}
