package com.framegeneration.fsr3;

import java.io.Closeable;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.file.Files;
import java.nio.file.Paths;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3Utils - utils for framegeneration
 * @details Provides functionality for the FSR3Utils module.
 */
public class FSR3Utils {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Utils");

    public static boolean isDevelopmentEnvironment() {
        return System.getProperty("net.minecraftforge.gradle.GradleStart") != null ||
               System.getProperty("idea.active") != null ||
               System.getProperty("idea.run") != null;
    }

    public static boolean isTestEnvironment() {
        return System.getProperty("fml.test") != null ||
               System.getProperty("forge.test") != null;
    }

    public static String loadResourceAsString(String path) {
        try (InputStream is = FSR3Utils.class.getClassLoader().getResourceAsStream(path)) {
            if (is == null) {
                LOGGER.warn("：{}，", path);
                return "";
            }
            return new String(is.readAllBytes());
        } catch (IOException e) {
            LOGGER.error("：{} - {}", path, e.getMessage());
            return "";
        }
    }

    public static ByteBuffer loadResourceAsByteBuffer(String path) {
        try (InputStream is = FSR3Utils.class.getClassLoader().getResourceAsStream(path)) {
            if (is == null) {
                LOGGER.warn("：{}，", path);
                return ByteBuffer.allocateDirect(0);
            }

            byte[] data = is.readAllBytes();
            ByteBuffer buffer = ByteBuffer.allocateDirect(data.length);
            buffer.put(data);
            buffer.rewind();

            return buffer;
        } catch (IOException e) {
            LOGGER.error("：{} - {}", path, e.getMessage());
            return ByteBuffer.allocateDirect(0);
        }
    }

    public static void saveBufferToFile(ByteBuffer buffer, String path) throws IOException {
        buffer.rewind();
        byte[] data = new byte[buffer.remaining()];
        buffer.get(data);

        Files.write(Paths.get(path), data);

        LOGGER.info("：{}", path);
    }

    public static String formatBytes(long bytes) {
        if (bytes < 1024) {
            return bytes + " B";
        } else if (bytes < 1024 * 1024) {
            return String.format("%.2f KB", bytes / 1024.0);
        } else if (bytes < 1024 * 1024 * 1024) {
            return String.format("%.2f MB", bytes / (1024.0 * 1024.0));
        } else {
            return String.format("%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0));
        }
    }

    public static String formatMillis(double ms) {
        if (ms < 1.0) {
            return String.format("%.3f µs", ms * 1000);
        } else if (ms < 1000) {
            return String.format("%.2f ms", ms);
        } else {
            return String.format("%.2f s", ms / 1000);
        }
    }

    public static void checkGLError(String location) {
        int error = GL11.glGetError();
        if (error != GL11.GL_NO_ERROR) {
            LOGGER.error("OpenGL  @ {}: {}", location, error);
        }
    }

    public static void enableVerboseGLErrorChecking() {
        if (isDevelopmentEnvironment()) {
            LOGGER.info(" OpenGL ");
        }
    }

    public static String getSystemInfo() {
        StringBuilder sb = new StringBuilder();

        sb.append("System Info:\n");
        sb.append("  OS: ").append(System.getProperty("os.name")).append(" ")
          .append(System.getProperty("os.version")).append("\n");
        sb.append("  Arch: ").append(System.getProperty("os.arch")).append("\n");
        sb.append("  Java Version: ").append(System.getProperty("java.version")).append("\n");
        sb.append("  Java Vendor: ").append(System.getProperty("java.vendor")).append("\n");
        sb.append("  MaxMemory: ").append(formatBytes(Runtime.getRuntime().maxMemory())).append("\n");
        sb.append("  CPU Cores: ").append(Runtime.getRuntime().availableProcessors()).append("\n");

        return sb.toString();
    }

    public static void logSystemInfo() {
        LOGGER.info("[SYSINFO] System:");
        LOGGER.info("   OS: {} {}", System.getProperty("os.name"), System.getProperty("os.version"));
        LOGGER.info("   Arch: {}", System.getProperty("os.arch"));
        LOGGER.info("   Java: {} ({})", System.getProperty("java.version"), System.getProperty("java.vendor"));
        LOGGER.info("   MaxMemory: {}", formatBytes(Runtime.getRuntime().maxMemory()));
        LOGGER.info("   CPU Cores: {}", Runtime.getRuntime().availableProcessors());
    }

    public static float halton(int index, int base) {
        float result = 0.0f;
        float f = 1.0f / base;
        int i = index;

        while (i > 0) {
            result += f * (i % base);
            i /= base;
            f /= base;
        }

        return result;
    }

    public static float lerp(float a, float b, float t) {
        return a + (b - a) * t;
    }

    public static float smoothstep(float edge0, float edge1, float x) {
        float t = (x - edge0) / (edge1 - edge0);
        return t * t * (3.0f - 2.0f * t);
    }

    public static float clamp(float value, float min, float max) {
        return Math.max(min, Math.min(max, value));
    }

    public static int clamp(int value, int min, int max) {
        return Math.max(min, Math.min(max, value));
    }

    public static <T> T[] swap(T[] array, int i, int j) {
        T temp = array[i];
        array[i] = array[j];
        array[j] = temp;
        return array;
    }

    public static boolean isNullOrEmpty(String str) {
        return str == null || str.isEmpty();
    }

    public static void closeQuietly(Closeable closeable) {
        if (closeable != null) {
            try {
                closeable.close();
            } catch (IOException e) {
                LOGGER.warn("：{}", e.getMessage());
            }
        }
    }

    public static File createTempDirectory(String prefix) throws IOException {
        File tempDir = Files.createTempDirectory(prefix).toFile();
        tempDir.deleteOnExit();
        return tempDir;
    }

    public static boolean deleteDirectory(File directory) {
        if (!directory.exists()) {
            return true;
        }

        File[] files = directory.listFiles();
        if (files != null) {
            for (File file : files) {
                if (file.isDirectory()) {
                    deleteDirectory(file);
                } else {
                    file.delete();
                }
            }
        }

        return directory.delete();
    }

    public static String getSimpleClassName(Class<?> clazz) {
        return clazz.getSimpleName();
    }

    public static String getCurrentThreadName() {
        return Thread.currentThread().getName();
    }

    public static void sleep(long ms) {
        try {
            Thread.sleep(ms);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }

    public static double nsToMs(long nanos) {
        return nanos / 1_000_000.0;
    }

    public static long msToNs(double millis) {
        return (long)(millis * 1_000_000.0);
    }
}
