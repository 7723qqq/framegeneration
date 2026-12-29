package com.framegeneration.fsr3;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.nio.file.StandardOpenOption;
import java.security.MessageDigest;
import java.util.concurrent.locks.ReentrantLock;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief SelfContainedNativeLoader component for framegeneration
 * @details Provides functionality for the SelfContainedNativeLoader module.
 */
public class SelfContainedNativeLoader {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/NativeLoader");

    private static volatile boolean nativeLoaded = false;
    private static volatile boolean wasEverLoaded = false;
    private static volatile String failureReason = null;
    private static volatile String lastLoadedPath = null;
    private static final ReentrantLock LOAD_LOCK = new ReentrantLock();

    private static final long MIN_VALID_LIBRARY_SIZE = FSR3Constants.MIN_VALID_LIBRARY_SIZE;
    private static final long MIN_MAIN_LIBRARY_SIZE = FSR3Constants.MIN_MAIN_LIBRARY_SIZE;

    private static final String NATIVE_LIB_NAME_WINDOWS = FSR3Constants.NATIVE_LIBRARY_WINDOWS;
    private static final String NATIVE_LIB_NAME_MACOS = FSR3Constants.NATIVE_LIBRARY_MACOS;

    private static final String[] AMD_RUNTIME_DLLS = {
        FSR3Constants.AMD_FIDELITYFX_VK_DLL
    };

    public static boolean loadNativeLibrary() {
        if (nativeLoaded) {
            LOGGER.info("Native library already loaded");
            return true;
        }

        if (Boolean.getBoolean("framegeneration.native.disable")) {
            failureReason = "Native library loading is disabled by framegeneration.native.disable";
            LOGGER.info("{}", failureReason);
            return false;
        }

        LOAD_LOCK.lock();
        try {
            if (nativeLoaded) {
                return true;
            }

            LOGGER.info("Starting native library loading...");

            String os = System.getProperty("os.name").toLowerCase();
            String arch = System.getProperty("os.arch").toLowerCase();

            String platform;
            String libName;

            if (os.contains("win")) {
                platform = "windows";
                libName = NATIVE_LIB_NAME_WINDOWS;
            } else if (os.contains("mac")) {
                platform = "macos";
                libName = NATIVE_LIB_NAME_MACOS;
            } else {
                failureReason = "Unsupported OS: " + os;
                LOGGER.error("{}", failureReason);
                return false;
            }

            if (!arch.contains("64")) {
                failureReason = "Requires 64-bit system, current architecture: " + arch;
                LOGGER.error("{}", failureReason);
                return false;
            }

            LOGGER.info("Platform: {}, Architecture: {}", platform, arch);

            Path nativeDir = getNativeLibraryDirectory();
            if (nativeDir == null) {
                failureReason = "Cannot determine native library directory";
                LOGGER.error("{}", failureReason);
                return false;
            }

            if (!Files.exists(nativeDir)) {
                try {
                    Files.createDirectories(nativeDir);
                    LOGGER.info("Creating native library directory: {}", nativeDir);
                } catch (IOException e) {
                    failureReason = "Cannot create native library directory: " + e.getMessage();
                    LOGGER.error("{}", failureReason);
                    return false;
                }
            }

            if (platform.equals("windows")) {
                extractAndLoadDependencies(platform, nativeDir);
            }

            Path nativeFile = extractNativeLibrary(platform, libName, nativeDir);
            if (nativeFile == null || !Files.exists(nativeFile)) {
                failureReason = "Cannot extract native library: " + libName;
                LOGGER.error("{}", failureReason);
                return false;
            }

            long fileSize = Files.size(nativeFile);
            if (fileSize < MIN_MAIN_LIBRARY_SIZE) {
                failureReason = String.format(
                    "Main native library file too small (%d bytes < %d bytes)",
                    fileSize, MIN_MAIN_LIBRARY_SIZE
                );
                LOGGER.error("{}", failureReason);
                Files.deleteIfExists(nativeFile);
                return false;
            }

            // P0-B: SHA-256 DLL validation before loading
            if (!FSR3Constants.SKIP_SHA256_VALIDATION) {
                String expectedHash = getExpectedSha256(platform, libName);
                if (expectedHash != null && !expectedHash.equals(FSR3Constants.SHA256_PLACEHOLDER)) {
                    if (!validateFileSha256(nativeFile, expectedHash)) {
                        failureReason = "SHA-256 hash validation failed for " + libName +
                            ". The native library may have been tampered with or corrupted.";
                        LOGGER.error("{}", failureReason);
                        Files.deleteIfExists(nativeFile);
                        return false;
                    }
                    LOGGER.info("SHA-256 hash validated for {}", libName);
                } else {
                    LOGGER.warn("SHA-256 validation skipped for {} (no build-generated hash for this platform)", libName);
                }
            }

            LOGGER.info("Preparing to load native library: {}", nativeFile.toAbsolutePath());
            LOGGER.info("Native library file exists: {}", Files.exists(nativeFile));
            LOGGER.info("Native library file size: {} bytes", fileSize);

            try {
                System.load(nativeFile.toAbsolutePath().toString());
                LOGGER.info("System.load() call succeeded");
            } catch (UnsatisfiedLinkError e) {
                LOGGER.error("System.load() UnsatisfiedLinkError: {}", e.getMessage());
                LOGGER.error("System.load() UnsatisfiedLinkError stack trace:", e);
                throw e;
            } catch (SecurityException e) {
                LOGGER.error("System.load() SecurityException: {}", e.getMessage());
                LOGGER.error("System.load() SecurityException stack trace:", e);
                throw e;
            } catch (NullPointerException e) {
                LOGGER.error("System.load() NullPointerException: {}", e.getMessage());
                LOGGER.error("System.load() NullPointerException stack trace:", e);
                throw e;
            } catch (Throwable e) {
                LOGGER.error("System.load() Unknown error: {}", e.getClass().getName() + ": " + e.getMessage());
                LOGGER.error("System.load() Unknown error stack trace:", e);
                throw e;
            }

            nativeLoaded = true;
            wasEverLoaded = true;
            lastLoadedPath = nativeFile.toAbsolutePath().toString();
            failureReason = null;

            LOGGER.info("Native library loaded successfully: {} ({} bytes)", nativeFile, fileSize);
            return true;

        } catch (UnsatisfiedLinkError e) {
            failureReason = "Native library loading failed: " + e.getMessage();
            LOGGER.error("{}", failureReason, e);
            return false;
        } catch (Exception e) {
            failureReason = "Loading failed: " + e.getMessage();
            LOGGER.error("{}", failureReason, e);
            return false;
        } finally {
            LOAD_LOCK.unlock();
        }
    }

    private static Path getNativeLibraryDirectory() {
        try {
            String tmpDir = System.getProperty("java.io.tmpdir");
            if (tmpDir != null) {
                Path nativesDir = Paths.get(tmpDir, "framegeneration_natives_" + System.getProperty("user.name", "user"));
                if (!Files.exists(nativesDir)) {
                    try {
                        Files.createDirectories(nativesDir);
                    } catch (IOException e) {
                        LOGGER.warn("Cannot create secure temp dir, falling back to game dir: {}", e.getMessage());
                    }
                }
                return nativesDir;
            }

            String gameDir = System.getProperty("user.dir");
            if (gameDir != null) {
                Path nativesDir = Paths.get(gameDir, FSR3Constants.NATIVE_LIB_DIR_NAME);
                return nativesDir;
            }

            String modDir = System.getProperty("fml.modFolder");
            if (modDir != null) {
                return Paths.get(modDir, FSR3Constants.NATIVE_LIB_DIR_NAME);
            }

            Path cwd = Paths.get("").toAbsolutePath();
            return cwd.resolve(FSR3Constants.NATIVE_LIB_DIR_NAME);

        } catch (Exception e) {
            LOGGER.error("Cannot determine native library directory: {}", e.getMessage());
            return null;
        }
    }

    private static void extractAndLoadDependencies(String platform, Path nativeDir) {
        for (String dllName : AMD_RUNTIME_DLLS) {
            try {
                Path dllPath = extractNativeLibrary(platform, dllName, nativeDir);
                if (dllPath != null && Files.exists(dllPath)) {
                    LOGGER.debug("AMD runtime DLL extracted: {} ({} bytes)", dllPath, Files.size(dllPath));
                    // NOTE: intentionally NOT System.load()ing here. Eager loading hung
                    // inside one AMD DLL's entry point on some machines (no logs, no
                    // return, init thread stuck forever). The main library does not
                    // link against these; whoever needs one loads it explicitly later.
                }
            } catch (Exception e) {
                LOGGER.debug("Cannot extract dependency {} (may not be required): {}", dllName, e.getMessage());
            }
        }
    }

    private static Path extractNativeLibrary(String platform, String libName, Path targetDir) throws IOException {
        Path nativeFile = targetDir.resolve(libName);

        String[] resourcePaths = {
            "native/" + platform + "/x64/" + libName,
            "assets/" + FSR3Constants.MOD_ID + "/native/" + platform + "/x64/" + libName,
            "native/" + libName,
            "/" + libName
        };

        InputStream inputStream = null;
        String foundPath = null;

        for (String resourcePath : resourcePaths) {
            inputStream = SelfContainedNativeLoader.class.getClassLoader().getResourceAsStream(resourcePath);
            if (inputStream != null) {
                foundPath = resourcePath;
                break;
            }
        }

        if (inputStream == null) {
            if (libName.equals(NATIVE_LIB_NAME_WINDOWS) ||
                libName.equals(NATIVE_LIB_NAME_MACOS)) {
                failureReason = "Cannot find native library in JAR. Please ensure one of the following paths is included: " +
                               String.join(", ", resourcePaths);
                LOGGER.error("{}", failureReason);
            }
            return null;
        }

        long minSize = isMainLibrary(libName) ? MIN_MAIN_LIBRARY_SIZE : MIN_VALID_LIBRARY_SIZE;

        Path tempFile = targetDir.resolve(libName + ".tmp");

        LOGGER.info("Extracting native library: {} -> {} (temp: {})", foundPath, nativeFile, tempFile);

        try (InputStream is = inputStream;
             OutputStream os = Files.newOutputStream(tempFile, StandardOpenOption.CREATE, StandardOpenOption.TRUNCATE_EXISTING)) {
            byte[] buffer = new byte[8192];
            int bytesRead;
            long totalBytes = 0;

            while ((bytesRead = is.read(buffer)) != -1) {
                os.write(buffer, 0, bytesRead);
                totalBytes += bytesRead;
            }

            LOGGER.info("Native library extraction complete: {} bytes", totalBytes);

            if (isMainLibrary(libName) && totalBytes < MIN_MAIN_LIBRARY_SIZE) {
                LOGGER.warn("Extracted main library file size insufficient: {} < {} bytes", totalBytes, MIN_MAIN_LIBRARY_SIZE);
            }
        } catch (IOException e) {
            try {
                Files.deleteIfExists(tempFile);
            } catch (IOException deleteEx) {
                LOGGER.warn("Failed to delete temp file: {}", tempFile);
            }
            throw e;
        }

        try {
            if (Files.exists(nativeFile)) {
                Files.deleteIfExists(nativeFile);
            }
            Files.move(tempFile, nativeFile, StandardCopyOption.REPLACE_EXISTING);
        } catch (IOException e) {
            try {
                Files.deleteIfExists(tempFile);
            } catch (IOException deleteEx) {
                LOGGER.warn("Failed to delete temp file: {}", tempFile);
            }
            throw e;
        }

        if (!platform.equals("windows")) {
            try {
                nativeFile.toFile().setExecutable(true);
            } catch (Exception e) {
                LOGGER.warn("Cannot set executable permission: {}", nativeFile);
            }
        }

        return nativeFile;
    }

    private static boolean isMainLibrary(String libName) {
        return libName.equals(NATIVE_LIB_NAME_WINDOWS) ||
               libName.equals(NATIVE_LIB_NAME_MACOS);
    }

    public static boolean isNativeLoaded() {
        return nativeLoaded;
    }

    public static String getFailureReason() {
        return failureReason;
    }

    public static boolean preLoadCheck() {
        try {
            String os = System.getProperty("os.name").toLowerCase();
            String arch = System.getProperty("os.arch").toLowerCase();

            LOGGER.info("Preload check: OS={}, Arch={}", os, arch);

            if (!os.contains("win") && !os.contains("mac")) {
                LOGGER.error("Unsupported OS: {}", os);
                return false;
            }

            if (!arch.contains("64")) {
                LOGGER.error("Requires 64-bit system, current: {}", arch);
                return false;
            }

            LOGGER.info("Preload check passed");
            return true;

        } catch (Exception e) {
            LOGGER.error("Preload check failed: {}", e.getMessage());
            return false;
        }
    }

    public static String getNativeLibraryPath() {
        if (!nativeLoaded || lastLoadedPath == null) {
            return null;
        }
        return lastLoadedPath;
    }

    public static String getLastLoadedPath() {
        return lastLoadedPath;
    }

    public static Path extractAndLoadLibrary(String dllName) {
        try {
            String os = System.getProperty("os.name").toLowerCase();
            if (!os.contains("win")) {
                return null;
            }

            Path nativeDir = getNativeLibraryDirectory();
            if (nativeDir == null) {
                return null;
            }

            if (!Files.exists(nativeDir)) {
                try {
                    Files.createDirectories(nativeDir);
                } catch (IOException e) {
                    LOGGER.warn("Cannot create native directory: {}", e.getMessage());
                    return null;
                }
            }

            Path dllPath = extractNativeLibrary("windows", dllName, nativeDir);
            if (dllPath != null && Files.exists(dllPath)) {
                long fileSize = Files.size(dllPath);
                if (fileSize < MIN_VALID_LIBRARY_SIZE) {
                    LOGGER.warn("DLL {} size {} bytes below minimum {}", dllName, fileSize, MIN_VALID_LIBRARY_SIZE);
                    return null;
                }
                System.load(dllPath.toAbsolutePath().toString());
                LOGGER.info("DLL loaded: {} ({} bytes)", dllName, fileSize);
                return dllPath;
            }
        } catch (Exception e) {
            LOGGER.warn("Cannot load DLL {}: {}", dllName, e.getMessage());
        }
        return null;
    }

    public static void cleanupExtractedLibraries() {
        try {
            Path nativeDir = getNativeLibraryDirectory();
            if (nativeDir != null && Files.exists(nativeDir)) {
                try (java.util.stream.Stream<Path> stream = Files.walk(nativeDir)) {
                    stream.filter(Files::isRegularFile)
                        .filter(p -> p.toString().endsWith(".tmp") ||
                                     p.toString().endsWith(".tmp.dll"))
                        .forEach(p -> {
                            try {
                                Files.deleteIfExists(p);
                                LOGGER.debug("Cleanup temp file: {}", p);
                            } catch (IOException e) {
                                LOGGER.debug("Cannot delete temp file: {}", p);
                            }
                        });
                }
                LOGGER.info("Native library temp files cleaned up");
            }
        } catch (Exception e) {
            LOGGER.warn("Error during DLL cleanup: {}", e.getMessage());
        }
    }

    public static void resetForTesting() {
        LOAD_LOCK.lock();
        try {
            if (wasEverLoaded) {
                failureReason = null;
                LOGGER.warn("[NativeLoader] resetForTesting called but native library was already loaded. " +
                    "JVM cannot reload native libraries. Only error state was reset.");
                return;
            }
            nativeLoaded = false;
            failureReason = null;
            lastLoadedPath = null;
        } finally {
            LOAD_LOCK.unlock();
        }
    }

    // P0-B: Get expected SHA-256 hash for the given platform and library name
    private static String getExpectedSha256(String platform, String libName) {
        if (libName.equals(NATIVE_LIB_NAME_WINDOWS)) {
            return FSR3Constants.SHA256_MAIN_NATIVE_WINDOWS;
        } else if (libName.equals(NATIVE_LIB_NAME_MACOS)) {
            return FSR3Constants.SHA256_MAIN_NATIVE_MACOS;
        } else if (libName.equals(FSR3Constants.AMD_FIDELITYFX_VK_DLL)) {
            return FSR3Constants.SHA256_AMD_VK_DLL;
        }
        return null;
    }

    // P0-B: Compute and validate SHA-256 hash of a file
    private static boolean validateFileSha256(Path file, String expectedHash) {
        try {
            MessageDigest digest = MessageDigest.getInstance("SHA-256");
            try (InputStream is = Files.newInputStream(file)) {
                byte[] buffer = new byte[8192];
                int bytesRead;
                while ((bytesRead = is.read(buffer)) != -1) {
                    digest.update(buffer, 0, bytesRead);
                }
            }
            byte[] hashBytes = digest.digest();
            StringBuilder hexString = new StringBuilder();
            for (byte b : hashBytes) {
                String hex = Integer.toHexString(0xff & b);
                if (hex.length() == 1) hexString.append('0');
                hexString.append(hex);
            }
            String actualHash = hexString.toString();
            boolean valid = actualHash.equalsIgnoreCase(expectedHash);
            if (!valid) {
                LOGGER.error("SHA-256 mismatch for {}: expected={}, actual={}", file, expectedHash, actualHash);
            }
            return valid;
        } catch (Exception e) {
            LOGGER.error("Failed to compute SHA-256 hash for {}: {}", file, e.getMessage());
            return false;
        }
    }
}
