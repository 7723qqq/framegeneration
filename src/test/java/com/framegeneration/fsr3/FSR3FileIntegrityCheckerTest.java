package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.AfterEach;
import static org.junit.jupiter.api.Assertions.*;

import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.List;

import com.framegeneration.util.ReflectionHelper;

/**
 * Unit tests for {@link FSR3FileIntegrityChecker}.
 * Pure POJO — no native dependencies. Covers Severity enum, FileCheckResult,
 * IntegrityReport, singleton lifecycle, and checkResource boundary conditions.
 */
public class FSR3FileIntegrityCheckerTest {

    /** Resets the singleton instance after each test so tests are isolated. */
    @BeforeEach
    @AfterEach
    void resetSingleton() {
        try {
            Field instanceField = FSR3FileIntegrityChecker.class.getDeclaredField("instance");
            ReflectionHelper.trySetAccessible(instanceField);
            instanceField.set(null, null);
        } catch (Exception e) {
            // If reflection fails, tests proceed with the live singleton
        }
    }

    // ========================================================================
    // Severity enum
    // ========================================================================

    @Test
    @DisplayName("Severity: enum has 4 entries in correct order")
    void testSeverityEnumSize() {
        assertEquals(4, FSR3FileIntegrityChecker.Severity.values().length);
        assertEquals(FSR3FileIntegrityChecker.Severity.CRITICAL,
                     FSR3FileIntegrityChecker.Severity.values()[0]);
        assertEquals(FSR3FileIntegrityChecker.Severity.HIGH,
                     FSR3FileIntegrityChecker.Severity.values()[1]);
        assertEquals(FSR3FileIntegrityChecker.Severity.MEDIUM,
                     FSR3FileIntegrityChecker.Severity.values()[2]);
        assertEquals(FSR3FileIntegrityChecker.Severity.LOW,
                     FSR3FileIntegrityChecker.Severity.values()[3]);
    }

    @Test
    @DisplayName("Severity: getDisplayName returns correct display strings")
    void testSeverityDisplayNames() {
        assertEquals("CRITICAL", FSR3FileIntegrityChecker.Severity.CRITICAL.getDisplayName());
        assertEquals("HIGH", FSR3FileIntegrityChecker.Severity.HIGH.getDisplayName());
        assertEquals("MEDIUM", FSR3FileIntegrityChecker.Severity.MEDIUM.getDisplayName());
        assertEquals("LOW", FSR3FileIntegrityChecker.Severity.LOW.getDisplayName());
    }

    @Test
    @DisplayName("Severity: ordinal values are sequential")
    void testSeverityOrdinals() {
        assertEquals(0, FSR3FileIntegrityChecker.Severity.CRITICAL.ordinal());
        assertEquals(1, FSR3FileIntegrityChecker.Severity.HIGH.ordinal());
        assertEquals(2, FSR3FileIntegrityChecker.Severity.MEDIUM.ordinal());
        assertEquals(3, FSR3FileIntegrityChecker.Severity.LOW.ordinal());
    }

    @Test
    @DisplayName("Severity: valueOf round-trip works")
    void testSeverityValueOf() {
        for (FSR3FileIntegrityChecker.Severity s : FSR3FileIntegrityChecker.Severity.values()) {
            assertSame(s, FSR3FileIntegrityChecker.Severity.valueOf(s.name()));
        }
    }

    // ========================================================================
    // FileCheckResult data class
    // ========================================================================

    @Test
    @DisplayName("FileCheckResult: constructor stores all fields correctly")
    void testFileCheckResultConstructor() {
        FSR3FileIntegrityChecker.FileCheckResult result =
            new FSR3FileIntegrityChecker.FileCheckResult(
                "fsr3_easu.spv",
                "shaders/spirv/fsr3_easu.spv",
                FSR3FileIntegrityChecker.Severity.CRITICAL,
                true,
                null
            );

        assertEquals("fsr3_easu.spv", result.getResourceName());
        assertEquals("shaders/spirv/fsr3_easu.spv", result.getFilePath());
        assertSame(FSR3FileIntegrityChecker.Severity.CRITICAL, result.getSeverity());
        assertTrue(result.exists());
        assertNull(result.getErrorMessage());
    }

    @Test
    @DisplayName("FileCheckResult: exists returns false when file is missing")
    void testFileCheckResultMissing() {
        FSR3FileIntegrityChecker.FileCheckResult result =
            new FSR3FileIntegrityChecker.FileCheckResult(
                "missing.dll",
                "native/windows/x64/missing.dll",
                FSR3FileIntegrityChecker.Severity.HIGH,
                false,
                "Resource not found"
            );

        assertFalse(result.exists());
        assertEquals("Resource not found", result.getErrorMessage());
    }

    @Test
    @DisplayName("FileCheckResult: all severity levels produce valid results")
    void testFileCheckResultAllSeverities() {
        for (FSR3FileIntegrityChecker.Severity s : FSR3FileIntegrityChecker.Severity.values()) {
            FSR3FileIntegrityChecker.FileCheckResult result =
                new FSR3FileIntegrityChecker.FileCheckResult("test", "test/path", s, true, null);
            assertSame(s, result.getSeverity(), "Severity should be preserved for " + s.name());
            assertTrue(result.exists());
        }
    }

    @Test
    @DisplayName("FileCheckResult: null error message is allowed")
    void testFileCheckResultNullErrorMessage() {
        FSR3FileIntegrityChecker.FileCheckResult result =
            new FSR3FileIntegrityChecker.FileCheckResult("ok", "ok/path",
                FSR3FileIntegrityChecker.Severity.LOW, true, null);
        assertNull(result.getErrorMessage());
        assertTrue(result.exists());
    }

    @Test
    @DisplayName("FileCheckResult: empty string fields are allowed")
    void testFileCheckResultEmptyFields() {
        FSR3FileIntegrityChecker.FileCheckResult result =
            new FSR3FileIntegrityChecker.FileCheckResult("", "",
                FSR3FileIntegrityChecker.Severity.MEDIUM, false, "");

        assertEquals("", result.getResourceName());
        assertEquals("", result.getFilePath());
        assertEquals("", result.getErrorMessage());
        assertFalse(result.exists());
    }

    // ========================================================================
    // IntegrityReport
    // ========================================================================

    @Test
    @DisplayName("IntegrityReport: empty report has no issues")
    void testEmptyReport() {
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        assertTrue(report.hasPassed(), "Empty report should have passed");
        assertFalse(report.hasCriticalIssues(), "Empty report should have no critical issues");
        assertEquals(0, report.getTotalChecked(), "Empty report should have 0 checked");
        assertEquals(0, report.getTotalMissing(), "Empty report should have 0 missing");
        assertTrue(report.getAllResults().isEmpty(), "All results should be empty");
        assertTrue(report.getMissingFiles().isEmpty(), "Missing files should be empty");
        assertTrue(report.getCriticalMissingFiles().isEmpty(), "Critical missing files should be empty");
    }

    @Test
    @DisplayName("IntegrityReport: all existing files means passed")
    void testAllExisting() {
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        report.addResult(makeResult("a", true, FSR3FileIntegrityChecker.Severity.LOW));
        report.addResult(makeResult("b", true, FSR3FileIntegrityChecker.Severity.MEDIUM));
        report.addResult(makeResult("c", true, FSR3FileIntegrityChecker.Severity.HIGH));
        report.addResult(makeResult("d", true, FSR3FileIntegrityChecker.Severity.CRITICAL));

        assertTrue(report.hasPassed());
        assertFalse(report.hasCriticalIssues());
        assertEquals(4, report.getTotalChecked());
        assertEquals(0, report.getTotalMissing());
    }

    @Test
    @DisplayName("IntegrityReport: missing files fail the check")
    void testMissingFiles() {
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        report.addResult(makeResult("exists", true, FSR3FileIntegrityChecker.Severity.LOW));
        report.addResult(makeResult("missing_high", false, FSR3FileIntegrityChecker.Severity.HIGH));
        report.addResult(makeResult("missing_critical", false, FSR3FileIntegrityChecker.Severity.CRITICAL));

        assertFalse(report.hasPassed());
        assertEquals(3, report.getTotalChecked());
        assertEquals(2, report.getTotalMissing());
    }

    @Test
    @DisplayName("IntegrityReport: critical missing files trigger hasCriticalIssues")
    void testCriticalMissingFiles() {
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        report.addResult(makeResult("ok1", true, FSR3FileIntegrityChecker.Severity.LOW));
        report.addResult(makeResult("critical_missing", false, FSR3FileIntegrityChecker.Severity.CRITICAL));
        report.addResult(makeResult("high_missing", false, FSR3FileIntegrityChecker.Severity.HIGH));

        assertTrue(report.hasCriticalIssues());
        assertEquals(1, report.getCriticalMissingFiles().size());
        assertEquals("critical_missing", report.getCriticalMissingFiles().get(0).getResourceName());
    }

    @Test
    @DisplayName("IntegrityReport: non-critical missing files do not trigger hasCriticalIssues")
    void testNonCriticalMissing() {
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        report.addResult(makeResult("missing_high", false, FSR3FileIntegrityChecker.Severity.HIGH));
        report.addResult(makeResult("missing_low", false, FSR3FileIntegrityChecker.Severity.LOW));

        assertFalse(report.hasCriticalIssues(), "Non-critical missing should not report critical issues");
        assertEquals(2, report.getTotalMissing());
        assertTrue(report.getCriticalMissingFiles().isEmpty());
    }

    @Test
    @DisplayName("IntegrityReport: addResult distributes to all three lists correctly")
    void testResultDistribution() {
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        FSR3FileIntegrityChecker.FileCheckResult existing =
            makeResult("existing.spv", true, FSR3FileIntegrityChecker.Severity.LOW);
        FSR3FileIntegrityChecker.FileCheckResult missingLow =
            makeResult("missing_low.txt", false, FSR3FileIntegrityChecker.Severity.LOW);
        FSR3FileIntegrityChecker.FileCheckResult missingCritical =
            makeResult("missing_critical.dll", false, FSR3FileIntegrityChecker.Severity.CRITICAL);

        report.addResult(existing);
        report.addResult(missingLow);
        report.addResult(missingCritical);

        // All results includes everything
        assertEquals(3, report.getAllResults().size());

        // Missing files includes only non-existing
        assertEquals(2, report.getMissingFiles().size());
        assertTrue(report.getMissingFiles().contains(missingLow));
        assertTrue(report.getMissingFiles().contains(missingCritical));

        // Critical missing files includes only CRITICAL + non-existing
        assertEquals(1, report.getCriticalMissingFiles().size());
        assertTrue(report.getCriticalMissingFiles().contains(missingCritical));
        assertFalse(report.getCriticalMissingFiles().contains(missingLow));
        assertFalse(report.getCriticalMissingFiles().contains(existing));
    }

    @Test
    @DisplayName("IntegrityReport: returns mutable lists that reflect live state")
    void testMutableLists() {
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        List<FSR3FileIntegrityChecker.FileCheckResult> allResults = report.getAllResults();
        List<FSR3FileIntegrityChecker.FileCheckResult> missingFiles = report.getMissingFiles();
        List<FSR3FileIntegrityChecker.FileCheckResult> criticalMissing = report.getCriticalMissingFiles();

        assertTrue(allResults.isEmpty());
        assertTrue(missingFiles.isEmpty());
        assertTrue(criticalMissing.isEmpty());

        report.addResult(makeResult("test", false, FSR3FileIntegrityChecker.Severity.CRITICAL));

        assertEquals(1, allResults.size());
        assertEquals(1, missingFiles.size());
        assertEquals(1, criticalMissing.size());
    }

    // ========================================================================
    // Singleton pattern
    // ========================================================================

    @Test
    @DisplayName("Singleton: getInstance returns non-null instance")
    void testGetInstance() {
        FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
        assertNotNull(checker, "getInstance should never return null");
    }

    @Test
    @DisplayName("Singleton: multiple calls return the same instance")
    void testSingletonIdentity() {
        FSR3FileIntegrityChecker a = FSR3FileIntegrityChecker.getInstance();
        FSR3FileIntegrityChecker b = FSR3FileIntegrityChecker.getInstance();
        assertSame(a, b, "Multiple getInstance calls should return the same object");
    }

    // ========================================================================
    // checkResource boundary conditions (via reflection)
    // ========================================================================

    @Test
    @DisplayName("checkResource: empty path does not crash")
    void testCheckResourceEmptyPath() throws Exception {
        FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        invokeCheckResource(checker, "", FSR3FileIntegrityChecker.Severity.LOW, report);

        assertEquals(1, report.getTotalChecked());
        assertEquals(1, report.getTotalMissing());
        assertFalse(report.hasPassed());
    }

    @Test
    @DisplayName("checkResource: DLL path produces extended error message")
    void testCheckResourceDllPath() throws Exception {
        FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        invokeCheckResource(checker, "native/windows/x64/test.dll",
            FSR3FileIntegrityChecker.Severity.CRITICAL, report);

        assertEquals(1, report.getTotalChecked());
        assertEquals(1, report.getTotalMissing());

        // The missing file should have a DLL-specific error message
        FSR3FileIntegrityChecker.FileCheckResult result = report.getMissingFiles().get(0);
        assertTrue(result.getErrorMessage().contains("native library"),
                   "DLL error message should mention native library");
    }

    @Test
    @DisplayName("checkResource: non-DLL path has simple error message")
    void testCheckResourceNonDllPath() throws Exception {
        FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        invokeCheckResource(checker, "shaders/spirv/missing.spv",
            FSR3FileIntegrityChecker.Severity.HIGH, report);

        assertEquals(1, report.getTotalChecked());
        assertEquals(1, report.getTotalMissing());

        FSR3FileIntegrityChecker.FileCheckResult result = report.getMissingFiles().get(0);
        assertEquals("Resource not found", result.getErrorMessage());
    }

    @Test
    @DisplayName("checkResource: path with multiple dots is handled")
    void testCheckResourceMultiDotPath() throws Exception {
        FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        invokeCheckResource(checker, "some.path.with.dots/file.name.ext",
            FSR3FileIntegrityChecker.Severity.MEDIUM, report);

        assertEquals(1, report.getTotalChecked());
        assertEquals(1, report.getTotalMissing());
    }

    @Test
    @DisplayName("checkResource: path with no extension is handled")
    void testCheckResourceNoExtension() throws Exception {
        FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
        FSR3FileIntegrityChecker.IntegrityReport report =
            new FSR3FileIntegrityChecker.IntegrityReport();

        invokeCheckResource(checker, "shaders/no_extension",
            FSR3FileIntegrityChecker.Severity.LOW, report);

        assertEquals(1, report.getTotalChecked());
        assertEquals(1, report.getTotalMissing());
    }

    // ========================================================================
    // performFullCheck (exercises the full pipeline without native deps)
    // ========================================================================

    @Test
    @DisplayName("performFullCheck: returns a report with all resource categories")
    void testPerformFullCheck() {
        FSR3FileIntegrityChecker checker = FSR3FileIntegrityChecker.getInstance();
        FSR3FileIntegrityChecker.IntegrityReport report = checker.performFullCheck();

        // Should have checked all 12 resources (4 critical + 4 high + 4 medium)
        assertEquals(12, report.getTotalChecked(),
                     "Full check should examine all 12 resources");

        // NOTE: resources shipped under src/main/resources resolve on the test
        // classpath, so the missing count is environment-dependent. Only assert
        // structural consistency: every result belongs to a known category and
        // checked == missing + present.
        long critical = report.getAllResults().stream()
            .filter(r -> r.getSeverity() == FSR3FileIntegrityChecker.Severity.CRITICAL).count();
        long high = report.getAllResults().stream()
            .filter(r -> r.getSeverity() == FSR3FileIntegrityChecker.Severity.HIGH).count();
        long medium = report.getAllResults().stream()
            .filter(r -> r.getSeverity() == FSR3FileIntegrityChecker.Severity.MEDIUM).count();
        assertEquals(4, critical, "Full check should cover 4 critical resources");
        assertEquals(4, high, "Full check should cover 4 high-priority resources");
        assertEquals(4, medium, "Full check should cover 4 medium-priority resources");
        long present = report.getAllResults().stream().filter(r -> r.exists()).count();
        assertEquals(report.getTotalChecked(), report.getTotalMissing() + present,
                     "checked should equal missing + present");
    }

    // ========================================================================
    // Helpers
    // ========================================================================

    /** Creates a FileCheckResult with the given parameters. */
    private FSR3FileIntegrityChecker.FileCheckResult makeResult(
            String resourceName, boolean exists, FSR3FileIntegrityChecker.Severity severity) {
        return new FSR3FileIntegrityChecker.FileCheckResult(
            resourceName, "test/" + resourceName, severity, exists,
            exists ? null : "Resource not found"
        );
    }

    /** Invokes the private checkResource method via reflection. */
    @SuppressWarnings("unchecked")
    private void invokeCheckResource(
            FSR3FileIntegrityChecker checker,
            String resourcePath,
            FSR3FileIntegrityChecker.Severity severity,
            FSR3FileIntegrityChecker.IntegrityReport report) throws Exception {
        Method method = FSR3FileIntegrityChecker.class.getDeclaredMethod(
            "checkResource", String.class, FSR3FileIntegrityChecker.Severity.class,
            FSR3FileIntegrityChecker.IntegrityReport.class);
        ReflectionHelper.trySetAccessible(method);
        ReflectionHelper.safeInvokeMethod(method, checker, resourcePath, severity, report);
    }
}