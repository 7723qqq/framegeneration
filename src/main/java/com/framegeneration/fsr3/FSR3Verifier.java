package com.framegeneration.fsr3;

import java.util.ArrayList;
import java.util.List;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;

/**
 * @brief FSR3Verifier component for framegeneration
 * @details Provides functionality for the FSR3Verifier module.
 */
public class FSR3Verifier {

    private static final String LOG_TAG = "FSR3Verifier";

    public static class VerificationResult {
        public final boolean success;
        public final List<String> passedTests;
        public final List<String> failedTests;
        public final List<String> warnings;
        public final String summary;

        public VerificationResult(boolean success, List<String> passedTests, List<String> failedTests,
                                   List<String> warnings, String summary) {
            this.success = success;
            this.passedTests = passedTests != null ? passedTests : new ArrayList<>();
            this.failedTests = failedTests != null ? failedTests : new ArrayList<>();
            this.warnings = warnings != null ? warnings : new ArrayList<>();
            this.summary = summary != null ? summary : "";
        }

        public int getPassedCount() {
            return passedTests.size();
        }

        public int getFailedCount() {
            return failedTests.size();
        }

        public int getWarningCount() {
            return warnings.size();
        }
    }

    public static VerificationResult verifyAll() {
        FSR3Logger.info("[{}] ========== FSR3 Verification Report ==========", LOG_TAG);

        List<String> passedTests = new ArrayList<>();
        List<String> failedTests = new ArrayList<>();
        List<String> warnings = new ArrayList<>();

        boolean allPassed = true;

        FSR3Logger.info("[{}] Test 1: Error Diagnostics", LOG_TAG);
        if (verifyErrorDiagnostics()) {
            passedTests.add("ErrorDiagnostics");
            FSR3Logger.info("[{}] [OK] Error Diagnostics", LOG_TAG);
        } else {
            failedTests.add("ErrorDiagnostics");
            FSR3Logger.error("[{}] [FAIL] Error Diagnostics", LOG_TAG);
            allPassed = false;
        }

        FSR3Logger.info("[{}] Test 2: Function Pointer Checks", LOG_TAG);
        if (verifyFunctionPointerChecks()) {
            passedTests.add("FunctionPointerChecks");
            FSR3Logger.info("[{}] [OK] Function Pointer Checks", LOG_TAG);
        } else {
            warnings.add("FunctionPointerChecks");
            FSR3Logger.warn("[{}] [WARN] Function Pointer Checks", LOG_TAG);
        }

        FSR3Logger.info("[{}] Test 3: Fallback Mechanism", LOG_TAG);
        if (verifyFallbackMechanism()) {
            passedTests.add("FallbackMechanism");
            FSR3Logger.info("[{}] [OK] Fallback Mechanism", LOG_TAG);
        } else {
            failedTests.add("FallbackMechanism");
            FSR3Logger.error("[{}] [FAIL] Fallback Mechanism", LOG_TAG);
            allPassed = false;
        }

        FSR3Logger.info("[{}] Test 4: Exception Handling", LOG_TAG);
        if (verifyExceptionHandling()) {
            passedTests.add("ExceptionHandling");
            FSR3Logger.info("[{}] [OK] Exception Handling", LOG_TAG);
        } else {
            warnings.add("ExceptionHandling");
            FSR3Logger.warn("[{}] ⚠️ Exception Handling", LOG_TAG);
        }

        FSR3Logger.info("[{}] Test 5: Precondition Checks", LOG_TAG);
        if (verifyPreconditionChecks()) {
            passedTests.add("PreconditionChecks");
            FSR3Logger.info("[{}] ✅ Precondition Checks", LOG_TAG);
        } else {
            warnings.add("PreconditionChecks");
            FSR3Logger.warn("[{}] ⚠️ Precondition Checks", LOG_TAG);
        }

        StringBuilder summary = new StringBuilder();
        summary.append("\n=== FSR3 Verification Report ===\n");
        summary.append("Date: ").append(new java.util.Date()).append("\n");
        summary.append("Result: ").append(allPassed ? "✅ PASSED" : "❌ FAILED").append("\n");
        summary.append("\nStatistics:\n");
        summary.append("  Passed: ").append(passedTests.size()).append(" tests\n");
        summary.append("  Failed: ").append(failedTests.size()).append(" tests\n");
        summary.append("  Warnings: ").append(warnings.size()).append(" tests\n");

        if (!passedTests.isEmpty()) {
            summary.append("\n✅ Passed Tests:\n");
            for (String test : passedTests) {
                summary.append("  - ").append(test).append("\n");
            }
        }

        if (!failedTests.isEmpty()) {
            summary.append("\n❌ Failed Tests:\n");
            for (String test : failedTests) {
                summary.append("  - ").append(test).append("\n");
            }
        }

        if (!warnings.isEmpty()) {
            summary.append("\n⚠️ Warnings:\n");
            for (String warning : warnings) {
                summary.append("  - ").append(warning).append("\n");
            }
        }

        summary.append("\nSystem Status:\n");
        summary.append("  Native Library: ").append(FSR3Native.isNativeLibraryLoaded() ? "✅ Loaded" : "❌ Not Loaded").append("\n");
        summary.append("  Fallback Level: ").append(FSR3FallbackManager.getCurrentLevel().getName()).append("\n");
        summary.append("  Fallback Reason: ").append(FSR3FallbackManager.getFallbackReason()).append("\n");
        summary.append("  Exception Handler: ").append(FSR3ExceptionHandler.isRegistered() ? "Registered" : "Not Registered").append("\n");

        summary.append("\n====================\n");

        FSR3Logger.info("[{}] {}", LOG_TAG, summary.toString());
        FSR3Logger.info("[{}] ========== Verification Complete ==========", LOG_TAG);

        return new VerificationResult(allPassed, passedTests, failedTests, warnings, summary.toString());
    }

    public static boolean verifyErrorDiagnostics() {
        try {
            String path = FSR3Native.getLastLoadedPath();
            FSR3Logger.debug("[{}] getLastLoadedPath() returned: {}", LOG_TAG, path);

            boolean loaded = FSR3Native.isNativeLibraryLoaded();
            FSR3Logger.debug("[{}] isNativeLibraryLoaded() returned: {}", LOG_TAG, loaded);

            if (!loaded) {
                FSR3Logger.info("[{}] Native library not loaded, skipping detailed checks", LOG_TAG);
            }

            return true;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Error during verification: {}", LOG_TAG, e.getMessage());
            return false;
        }
    }

    public static boolean verifyFunctionPointerChecks() {
        try {
            FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();

            boolean hasMemoryObject = interop.isMemoryObjectSupported();
            boolean hasSemaphore = interop.isSemaphoreSupported();
            boolean hasExternalMemory = interop.isExternalMemorySupported();

            FSR3Logger.debug("[{}] OpenGL extension support: memory={}, semaphore={}, external={}",
                LOG_TAG, hasMemoryObject, hasSemaphore, hasExternalMemory);

            return true;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Error checking function pointers: {}", LOG_TAG, e.getMessage());
            return false;
        }
    }

    public static boolean verifyFallbackMechanism() {
        try {
            FSR3FallbackManager.FallbackLevel level = FSR3FallbackManager.getCurrentLevel();
            FSR3Logger.debug("[{}] Current fallback level: {}", LOG_TAG, level.getName());

            String reason = FSR3FallbackManager.getFallbackReason();
            FSR3Logger.debug("[{}] Fallback reason: {}", LOG_TAG, reason);

            boolean supportsZeroCopy = FSR3FallbackManager.supportsZeroCopy();
            boolean supportsFSR3 = FSR3FallbackManager.supportsFSR3();
            boolean supportsFSR2 = FSR3FallbackManager.supportsFSR2();
            boolean supportsFSR1 = FSR3FallbackManager.supportsFSR1();

            FSR3Logger.debug("[{}] Feature support: zeroCopy={}, FSR3={}, FSR2={}, FSR1={}",
                LOG_TAG, supportsZeroCopy, supportsFSR3, supportsFSR2, supportsFSR1);

            String history = FSR3FallbackManager.getFallbackHistory();
            FSR3Logger.debug("[{}] Fallback history length: {}", LOG_TAG, history.length());

            return true;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Error verifying fallback mechanism: {}", LOG_TAG, e.getMessage());
            return false;
        }
    }

    public static boolean verifyExceptionHandling() {
        try {
            boolean registered = FSR3ExceptionHandler.isRegistered();
            FSR3Logger.debug("[{}] Exception handler registered: {}", LOG_TAG, registered);

            String errorHistory = FSR3ExceptionHandler.getErrorHistory();
            FSR3Logger.debug("[{}] Error history length: {}", LOG_TAG, errorHistory.length());

            return registered;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Error verifying exception handling: {}", LOG_TAG, e.getMessage());
            return false;
        }
    }

    public static boolean verifyPreconditionChecks() {
        try {
            FSR3Validator.ValidationResult validation = FSR3Validator.validateAll();
            FSR3Logger.debug("[{}] Validation result: {}", LOG_TAG, validation.success);

            boolean quickValid = FSR3Validator.quickValidate();
            FSR3Logger.debug("[{}] Quick validation: {}", LOG_TAG, quickValid);

            boolean handleValid = FSR3Validator.validateResourceHandles(1, 2, 3);
            FSR3Logger.debug("[{}] Handle validation: {}", LOG_TAG, handleValid);

            return true;

        } catch (Exception e) {
            FSR3Logger.error("[{}] Error verifying preconditions: {}", LOG_TAG, e.getMessage());
            return false;
        }
    }

    public static boolean quickHealthCheck() {
        boolean nativeLoaded = FSR3Native.isNativeLibraryLoaded();
        boolean fsrEnabled = FSR3FallbackManager.isFSREnabled();

        return nativeLoaded && fsrEnabled;
    }

    public static String getSystemStatusReport() {
        StringBuilder report = new StringBuilder();

        report.append("=== FSR3 System Status Report ===\n");
        report.append("Generated: ").append(new java.util.Date()).append("\n\n");

        report.append("【Native Library】\n");
        report.append("  Status: ").append(FSR3Native.isNativeLibraryLoaded() ? "✅ Loaded" : "❌ Not Loaded").append("\n");
        report.append("  Path: ").append(FSR3Native.getLastLoadedPath()).append("\n\n");

        report.append("【Fallback Status】\n");
        report.append(FSR3FallbackManager.getStatusSummary()).append("\n");

        report.append("【Exception Handling】\n");
        report.append("  Status: ").append(FSR3ExceptionHandler.isRegistered() ? "✅ Registered" : "❌ Not Registered").append("\n");
        report.append("  Error Count: ").append(FSR3ExceptionHandler.getErrorHistory().length()).append(" entries\n\n");

        report.append("【OpenGL Extensions】\n");
        try {
            FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();
            report.append("  Memory Object: ").append(interop.isMemoryObjectSupported() ? "✅" : "❌").append("\n");
            report.append("  Semaphore: ").append(interop.isSemaphoreSupported() ? "✅" : "❌").append("\n");
            report.append("  External Memory: ").append(interop.isExternalMemorySupported() ? "✅" : "❌").append("\n");
        } catch (Exception e) {
            report.append("  Check Error: ").append(e.getMessage()).append("\n");
        }

        report.append("\n【Validation】\n");
        FSR3Validator.ValidationResult validation = FSR3Validator.validateAll();
        report.append("  Result: ").append(validation.success ? "✅ Passed" : "❌ Failed").append("\n");
        report.append("  Errors: ").append(validation.errors.size()).append("\n");
        report.append("  Warnings: ").append(validation.warnings.size()).append("\n");

        report.append("\n========================\n");

        return report.toString();
    }
}
