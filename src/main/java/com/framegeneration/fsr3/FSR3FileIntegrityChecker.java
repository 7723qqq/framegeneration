package com.framegeneration.fsr3;

import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.FSR3Mod;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3FileIntegrityChecker component for framegeneration
 * @details Provides functionality for the FSR3FileIntegrityChecker module.
 */
public class FSR3FileIntegrityChecker {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FileIntegrityChecker");
    private static FSR3FileIntegrityChecker instance;

    public enum Severity {
        CRITICAL("CRITICAL"),
        HIGH("HIGH"),
        MEDIUM("MEDIUM"),
        LOW("LOW");

        private final String displayName;

        Severity(String displayName) {
            this.displayName = displayName;
        }

        public String getDisplayName() {
            return displayName;
        }
    }

    public static class FileCheckResult {
        private final String resourceName;
        private final String filePath;
        private final Severity severity;
        private final boolean exists;
        private final String errorMessage;

        public FileCheckResult(String resourceName, String filePath, Severity severity, boolean exists, String errorMessage) {
            this.resourceName = resourceName;
            this.filePath = filePath;
            this.severity = severity;
            this.exists = exists;
            this.errorMessage = errorMessage;
        }

        public String getResourceName() {
            return resourceName;
        }

        public String getFilePath() {
            return filePath;
        }

        public Severity getSeverity() {
            return severity;
        }

        public boolean exists() {
            return exists;
        }

        public String getErrorMessage() {
            return errorMessage;
        }
    }

    public static class IntegrityReport {
        private final List<FileCheckResult> allResults = new ArrayList<>();
        private final List<FileCheckResult> criticalMissingFiles = new ArrayList<>();
        private final List<FileCheckResult> missingFiles = new ArrayList<>();

        public void addResult(FileCheckResult result) {
            allResults.add(result);
            if (!result.exists()) {
                missingFiles.add(result);
                if (result.getSeverity() == Severity.CRITICAL) {
                    criticalMissingFiles.add(result);
                }
            }
        }

        public List<FileCheckResult> getAllResults() {
            return allResults;
        }

        public List<FileCheckResult> getCriticalMissingFiles() {
            return criticalMissingFiles;
        }

        public List<FileCheckResult> getMissingFiles() {
            return missingFiles;
        }

        public boolean hasCriticalIssues() {
            return !criticalMissingFiles.isEmpty();
        }

        /**
         * @return true if all checked resources exist (no issues at any severity level)
         */
        public boolean hasPassed() {
            return missingFiles.isEmpty();
        }

        public int getTotalChecked() {
            return allResults.size();
        }

        public int getTotalMissing() {
            return missingFiles.size();
        }
    }

    private static final String[] CRITICAL_RESOURCES = {
        "shaders/spirv/fsr3_easu.spv",
        "shaders/spirv/fsr3_rcas.spv",
        "shaders/spirv/fsr3_motion_vector.spv",
        "native/windows/x64/fsr3_vulkanmod.dll"
    };

    private static final String[] HIGH_PRIORITY_RESOURCES = {
        "shaders/spirv/fsr3_frame_generation.spv",
        "shaders/spirv/fsr3_optical_flow_compute.spv",
        "shaders/spirv/fsr3_reactive_mask.spv",
        "shaders/spirv/fsr3_temporal_accumulate.spv"
    };

    private static final String[] MEDIUM_PRIORITY_RESOURCES = {
        "shaders/spirv/fsr3_debug_visualization.spv",
        "shaders/spirv/fsr3_motion_vector_visualization.spv",
        "shaders/fsr3_easu.frag",
        "shaders/fsr3_easu.vert"
    };

    private FSR3FileIntegrityChecker() {
    }

    public static synchronized FSR3FileIntegrityChecker getInstance() {
        if (instance == null) {
            instance = new FSR3FileIntegrityChecker();
        }
        return instance;
    }

    public IntegrityReport performFullCheck() {
        IntegrityReport report = new IntegrityReport();

        LOGGER.info("Checking critical resources...");
        checkResources(CRITICAL_RESOURCES, Severity.CRITICAL, report);

        LOGGER.info("Checking high priority resources...");
        checkResources(HIGH_PRIORITY_RESOURCES, Severity.HIGH, report);

        LOGGER.info("Checking medium priority resources...");
        checkResources(MEDIUM_PRIORITY_RESOURCES, Severity.MEDIUM, report);

        return report;
    }

    private void checkResources(String[] resources, Severity severity, IntegrityReport report) {
        for (String resourcePath : resources) {
            checkResource(resourcePath, severity, report);
        }
    }

    private void checkResource(String resourcePath, Severity severity, IntegrityReport report) {
        // NOTE: an empty path resolves to the classpath root on some classloaders
        // (non-null stream) — treat it as missing explicitly instead.
        if (resourcePath == null || resourcePath.isEmpty()) {
            report.addResult(new FileCheckResult(
                "(empty path)", "", severity, false, "Empty resource path"
            ));
            LOGGER.warn("Missing resource: (empty path) [{}]", severity.getDisplayName());
            return;
        }

        boolean exists = false;
        String errorMessage = null;

        try (InputStream stream = FSR3Mod.class.getClassLoader().getResourceAsStream(resourcePath)) {
            if (stream != null) {
                exists = true;
            } else {
                errorMessage = "Resource not found";
                // Provide additional context for DLL files
                if (resourcePath.toLowerCase().endsWith(".dll")) {
                    errorMessage += " - Ensure the native library is present in resources/" + resourcePath;
                }
            }
        } catch (Exception e) {
            errorMessage = "Access error: " + e.getMessage();
        }

        FileCheckResult result = new FileCheckResult(
            getResourceName(resourcePath),
            resourcePath,
            severity,
            exists,
            errorMessage
        );

        report.addResult(result);

        if (!exists) {
            LOGGER.warn("Missing resource: {} [{}] - {}", resourcePath, severity.getDisplayName(), errorMessage);
        }
    }

    private String getResourceName(String path) {
        int lastSlash = path.lastIndexOf('/');
        if (lastSlash >= 0 && lastSlash < path.length() - 1) {
            return path.substring(lastSlash + 1);
        }
        return path;
    }
}
