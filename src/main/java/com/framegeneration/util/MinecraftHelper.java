package com.framegeneration.util;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import net.minecraft.client.Minecraft;
import com.framegeneration.util.ReflectionHelper;

/**
 * @brief MinecraftHelper - helper for framegeneration
 * @details Provides functionality for the MinecraftHelper module.
 */
public class MinecraftHelper {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/MinecraftHelper");
    private static volatile Minecraft cachedInstance = null;
    private static volatile boolean initializationAttempted = false;
    private static final Object LOCK = new Object();

    // Cached Window reflection results (avoid per-frame reflection scans)
    private static volatile Object cachedWindow = null;
    private static volatile Field cachedWindowField = null;
    private static volatile boolean windowCached = false;
    private static volatile Method cachedGetWidthMethod = null;
    private static volatile Method cachedGetHeightMethod = null;
    private static volatile boolean windowMethodsCached = false;

    private static final int DEFAULT_WINDOW_WIDTH = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private static final int DEFAULT_WINDOW_HEIGHT = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    /**
     * @deprecated Since v1.2.0. Use {@link Minecraft#getInstance()} instead.
     *     {@code Minecraft.getInstance()} is the canonical public API in Minecraft 1.20.1.
     *     This method will be removed in a future version.
     */
    @Deprecated(since = "1.2.0", forRemoval = true)
    public static Minecraft getMinecraft() {
        if (cachedInstance != null) {
            return cachedInstance;
        }

        synchronized (LOCK) {
            if (cachedInstance != null) {
                return cachedInstance;
            }

            if (initializationAttempted) {
                return createFallbackInstance();
            }

            initializationAttempted = true;

            try {
                LOGGER.info("Attempting to get Minecraft instance...");
                LOGGER.info("Minecraft class: {}", Minecraft.class.getName());

                Field[] allFields = Minecraft.class.getDeclaredFields();
                LOGGER.info("Total fields in Minecraft class: {}", allFields.length);

                String[] fieldNames = {"f_91076_", "f_91065_", "field_71432_P", "instance", "INSTANCE"};
                for (String fieldName : fieldNames) {
                    try {
                        LOGGER.debug("Trying field: {}", fieldName);
                        Field field = Minecraft.class.getDeclaredField(fieldName);
                        ReflectionHelper.trySetAccessible(field);
                        Object value = field.get(null);
                        LOGGER.debug("Field {} value: {}", fieldName, value);
                        if (value instanceof Minecraft) {
                            cachedInstance = (Minecraft) value;
                            LOGGER.info("Successfully obtained Minecraft instance via field: {}", fieldName);
                            return cachedInstance;
                        } else {
                            LOGGER.debug("Field {} is not a Minecraft instance, type: {}", fieldName,
                                value != null ? value.getClass().getName() : "null");
                        }
                    } catch (NoSuchFieldException e) {
                        LOGGER.debug("Field {} not found, trying next", fieldName);
                    } catch (Exception e) {
                        LOGGER.debug("Failed to access field {}: {} - {}", fieldName,
                            e.getClass().getSimpleName(), e.getMessage());
                    }
                }

                LOGGER.debug("getInstance() method not available in Minecraft 1.20.1");

                LOGGER.info("All standard methods failed, attempting direct field access");
                return tryDirectFieldAccess();
            } catch (Exception e) {
                LOGGER.error("Failed to get Minecraft instance: {} - {}",
                    e.getClass().getName(), e.getMessage() != null ? e.getMessage() : "no message", e);
                return createFallbackInstance();
            }
        }
    }

    private static Minecraft tryDirectFieldAccess() {
        try {
            LOGGER.info("Trying direct field access to find Minecraft instance...");
            Field[] fields = Minecraft.class.getDeclaredFields();
            LOGGER.info("Found {} fields in Minecraft class", fields.length);

            for (Field field : fields) {
                LOGGER.debug("Checking field: {} (type: {}, static: {})",
                    field.getName(), field.getType().getName(),
                    java.lang.reflect.Modifier.isStatic(field.getModifiers()));

                if (Minecraft.class.isAssignableFrom(field.getType())) {
                    LOGGER.info("Found Minecraft-typed field: {}", field.getName());
                    ReflectionHelper.trySetAccessible(field);
                    try {
                        Object value = field.get(null);
                        LOGGER.info("Field {} value: {}", field.getName(), value);
                        if (value instanceof Minecraft) {
                            Minecraft instance = (Minecraft) value;
                            cachedInstance = instance;
                            LOGGER.info("Found Minecraft instance via direct field access: {}", field.getName());
                            return instance;
                        } else {
                            LOGGER.warn("Field {} is Minecraft type but value is not: {}",
                                field.getName(), value != null ? value.getClass().getName() : "null");
                        }
                    } catch (Exception e) {
                        LOGGER.warn("Failed to get value from field {}: {} - {}",
                            field.getName(), e.getClass().getSimpleName(), e.getMessage());
                    }
                }
            }
            LOGGER.warn("No Minecraft instance found in any field");
        } catch (Exception e) {
            LOGGER.error("Direct field access failed: {} - {}", e.getClass().getName(), e.getMessage(), e);
        }
        return createFallbackInstance();
    }

    private static Minecraft createFallbackInstance() {
        LOGGER.warn("Unable to obtain Minecraft instance, returning null - some features may not work");
        return null;
    }

    public static void clearCache() {
        synchronized (LOCK) {
            cachedInstance = null;
            initializationAttempted = false;
            cachedWindow = null;
            cachedWindowField = null;
            windowCached = false;
            cachedGetWidthMethod = null;
            cachedGetHeightMethod = null;
            windowMethodsCached = false;
        }
    }

    public static Object getLevel(Minecraft mc) {
        if (mc == null) return null;

        try {
            String[] fieldNames = {"level", "f_91051_", "f_104385_"};

            for (String fieldName : fieldNames) {
                try {
                    Field levelField = Minecraft.class.getDeclaredField(fieldName);
                    ReflectionHelper.trySetAccessible(levelField);
                    Object level = levelField.get(mc);
                    if (level != null) {
                        return level;
                    }
                } catch (NoSuchFieldException e) {
                    LOGGER.debug("levelField not found: {}", e.getMessage());
                }
            }

            Field[] fields = Minecraft.class.getDeclaredFields();
            for (Field field : fields) {
                if (field.getType().getName().contains("ClientLevel")) {
                    ReflectionHelper.trySetAccessible(field);
                    Object level = field.get(mc);
                    if (level != null) {
                        LOGGER.debug("Found level field: {}", field.getName());
                        return level;
                    }
                }
            }
        } catch (Exception e) {
            LOGGER.debug("Failed to get level: {}", e.getMessage());
        }

        return null;
    }

    public static boolean hasWorld(Minecraft mc) {
        return getLevel(mc) != null;
    }

    public static int getRenderDistance() {
        try {
            Minecraft mc = getMinecraft();
            if (mc == null) {
                LOGGER.debug("Minecraft instance is null, returning default render distance");
                return 12;
            }

            try {
                Field optionsField = Minecraft.class.getDeclaredField("options");
                ReflectionHelper.trySetAccessible(optionsField);
                Object options = optionsField.get(mc);
                if (options != null) {
                    Field renderDistanceField = options.getClass().getDeclaredField("renderDistance");
                    ReflectionHelper.trySetAccessible(renderDistanceField);
                    return renderDistanceField.getInt(options);
                }
            } catch (Exception e) {
                LOGGER.debug("Failed to get render distance via standard field: {}", e.getMessage());
            }

            try {
                Field optionsField = Minecraft.class.getDeclaredField("f_91062_");
                ReflectionHelper.trySetAccessible(optionsField);
                Object options = optionsField.get(mc);
                if (options != null) {
                    Field renderDistanceField = options.getClass().getDeclaredField("f_91961_");
                    ReflectionHelper.trySetAccessible(renderDistanceField);
                    return renderDistanceField.getInt(options);
                }
            } catch (Exception e) {
                LOGGER.debug("Failed to get render distance via obfuscated field: {}", e.getMessage());
            }

            return 12;
        } catch (Exception e) {
            LOGGER.debug("Failed to get render distance: {}", e.getMessage());
            return 12;
        }
    }

    public static boolean isAvailable() {
        return getMinecraft() != null;
    }

    public static int getWindowWidth() {
        try {
            Minecraft mc = getMinecraft();
            if (mc == null) return DEFAULT_WINDOW_WIDTH;

            Object window = getWindow(mc);
            if (window == null) return DEFAULT_WINDOW_WIDTH;

            // Cache the width method on first call
            if (!windowMethodsCached) {
                cacheWindowMethods(window);
            }

            if (cachedGetWidthMethod != null) {
                try {
                    int width = (int) cachedGetWidthMethod.invoke(window);
                    if (width > 0) return width;
                } catch (Exception e) {
                    LOGGER.debug("[MinecraftHelper] Cached width method failed: {}", e.getMessage());
                    cachedGetWidthMethod = null;
                    windowMethodsCached = false;
                }
            }

            return DEFAULT_WINDOW_WIDTH;
        } catch (Exception e) {
            LOGGER.warn("[MinecraftHelper] Failed to get window width: {} - {}", e.getClass().getName(), e.getMessage());
            return DEFAULT_WINDOW_WIDTH;
        }
    }

    private static void cacheWindowMethods(Object window) {
        synchronized (LOCK) {
            if (windowMethodsCached) return;
            Class<?> windowClass = window.getClass();

            for (Method method : windowClass.getDeclaredMethods()) {
                if (method.getReturnType() != int.class || method.getParameterCount() != 0) continue;
                String name = method.getName().toLowerCase();
                if (cachedGetWidthMethod == null && (name.contains("width") || name.equals("m_85439_"))) {
                    ReflectionHelper.trySetAccessible(method);
                    cachedGetWidthMethod = method;
                }
                if (cachedGetHeightMethod == null && (name.contains("height") || name.equals("m_85440_"))) {
                    ReflectionHelper.trySetAccessible(method);
                    cachedGetHeightMethod = method;
                }
            }

            // Fallback: try getScreenWidth/getScreenHeight
            if (cachedGetWidthMethod == null) {
                try {
                    cachedGetWidthMethod = windowClass.getMethod("getScreenWidth");
                    ReflectionHelper.trySetAccessible(cachedGetWidthMethod);
                } catch (NoSuchMethodException ignored) {}
            }
            if (cachedGetHeightMethod == null) {
                try {
                    cachedGetHeightMethod = windowClass.getMethod("getScreenHeight");
                    ReflectionHelper.trySetAccessible(cachedGetHeightMethod);
                } catch (NoSuchMethodException ignored) {}
            }

            windowMethodsCached = true;
            LOGGER.debug("[MinecraftHelper] Cached window methods: width={}, height={}",
                cachedGetWidthMethod != null ? cachedGetWidthMethod.getName() : "null",
                cachedGetHeightMethod != null ? cachedGetHeightMethod.getName() : "null");
        }
    }

    public static int getWindowHeight() {
        try {
            Minecraft mc = getMinecraft();
            if (mc == null) return DEFAULT_WINDOW_HEIGHT;

            Object window = getWindow(mc);
            if (window == null) return DEFAULT_WINDOW_HEIGHT;

            // Cache the height method on first call
            if (!windowMethodsCached) {
                cacheWindowMethods(window);
            }

            if (cachedGetHeightMethod != null) {
                try {
                    int height = (int) cachedGetHeightMethod.invoke(window);
                    if (height > 0) return height;
                } catch (Exception e) {
                    LOGGER.debug("[MinecraftHelper] Cached height method failed: {}", e.getMessage());
                    cachedGetHeightMethod = null;
                    windowMethodsCached = false;
                }
            }

            return DEFAULT_WINDOW_HEIGHT;
        } catch (Exception e) {
            LOGGER.warn("[MinecraftHelper] Failed to get window height: {} - {}",
                e.getClass().getName(), e.getMessage());
            return DEFAULT_WINDOW_HEIGHT;
        }
    }

    public static boolean isFullscreen() {
        try {
            Minecraft mc = getMinecraft();
            if (mc == null) return false;

            Object window = getWindow(mc);
            if (window != null) {
                Method isFullscreen = window.getClass().getMethod("isFullscreen");
                return (boolean) isFullscreen.invoke(window);
            }
            return false;
        } catch (Exception e) {
            LOGGER.debug(": {}", e.getMessage());
            return false;
        }
    }

    private static Object getWindow(Minecraft mc) {
        if (windowCached && cachedWindow != null) {
            return cachedWindow;
        }

        try {
            // Try cached field first
            if (cachedWindowField != null) {
                try {
                    Object window = cachedWindowField.get(mc);
                    if (window != null) {
                        cachedWindow = window;
                        windowCached = true;
                        return window;
                    }
                } catch (Exception e) {
                    cachedWindowField = null;
                }
            }

            // First-time scan: find the Window field
            Field[] fields = Minecraft.class.getDeclaredFields();
            for (Field field : fields) {
                if (field.getType().getName().contains("Window")) {
                    ReflectionHelper.trySetAccessible(field);
                    Object window = field.get(mc);
                    if (window != null) {
                        cachedWindowField = field;
                        cachedWindow = window;
                        windowCached = true;
                        LOGGER.debug("[MinecraftHelper] Found Window via field: {}", field.getName());
                        return window;
                    }
                }
            }

            Method[] methods = Minecraft.class.getDeclaredMethods();
            for (Method method : methods) {
                if (method.getReturnType().getName().contains("Window") && method.getParameterCount() == 0) {
                    ReflectionHelper.trySetAccessible(method);
                    Object window = method.invoke(mc);
                    if (window != null) {
                        cachedWindow = window;
                        windowCached = true;
                        LOGGER.debug("[MinecraftHelper] Found Window via method: {}", method.getName());
                        return window;
                    }
                }
            }

            LOGGER.warn("[MinecraftHelper] Could not find Window object in Minecraft class");
            return null;
        } catch (Exception e) {
            LOGGER.warn("[MinecraftHelper] Failed to get Window object: {} - {}", e.getClass().getName(), e.getMessage());
            return null;
        }
    }

    public static boolean isNewerThanOrEqualTo(String version) throws IllegalStateException {
        Minecraft mc = getMinecraft();
        if (mc == null) {
            throw new IllegalStateException("Minecraft instance not available");
        }

        String minecraftVersion = null;
        try {
            Field versionField = Minecraft.class.getField("VERSION");
            ReflectionHelper.trySetAccessible(versionField);
            minecraftVersion = (String) versionField.get(null);
        } catch (NoSuchFieldException | IllegalAccessException e) {
            Method[] methods = Minecraft.class.getDeclaredMethods();
            for (Method method : methods) {
                if (method.getReturnType() == String.class && method.getParameterCount() == 0) {
                    String name = method.getName().toLowerCase();
                    if (name.contains("version") || name.contains("minecraftversion")) {
                        ReflectionHelper.trySetAccessible(method);
                        try {
                            minecraftVersion = (String) method.invoke(mc);
                        } catch (IllegalAccessException | java.lang.reflect.InvocationTargetException ex) {
                            LOGGER.debug("Failed to invoke version method: {}", ex.getMessage());
                        }
                        break;
                    }
                }
            }
        }
        if (minecraftVersion == null) {
            throw new IllegalStateException("Cannot determine Minecraft version");
        }

        String[] targetParts = version.split("\\.");
        String[] currentParts = minecraftVersion.split("\\.");

        int length = Math.max(targetParts.length, currentParts.length);
        for (int i = 0; i < length; i++) {
            int target = i < targetParts.length ? Integer.parseInt(targetParts[i]) : 0;
            int current = i < currentParts.length ? Integer.parseInt(currentParts[i]) : 0;

            if (current > target) return true;
            if (current < target) return false;
        }
        return true;
    }
}
