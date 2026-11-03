package com.framegeneration.fsr3;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.DisplayName;
import static org.junit.jupiter.api.Assertions.*;

/**
 * Unit tests for {@link GPUInfo}.
 * Pure POJO — no native dependencies.
 */
public class GPUInfoTest {

    // ========================================================================
    // Vendor constants
    // ========================================================================

    @Test
    @DisplayName("Vendor constants: correct values")
    void testVendorConstants() {
        assertEquals(0, GPUInfo.VENDOR_UNKNOWN);
        assertEquals(1, GPUInfo.VENDOR_NVIDIA);
        assertEquals(2, GPUInfo.VENDOR_AMD);
        assertEquals(3, GPUInfo.VENDOR_INTEL);
    }

    // ========================================================================
    // Constructor and getters
    // ========================================================================

    @Test
    @DisplayName("Constructor: fields stored correctly")
    void testConstructor() {
        GPUInfo info = new GPUInfo(GPUInfo.VENDOR_NVIDIA, "RTX 4090", true, true, true, true);
        assertEquals(GPUInfo.VENDOR_NVIDIA, info.getVendor());
        assertEquals("RTX 4090", info.getDeviceName());
        assertTrue(info.supportsFSR1());
        assertTrue(info.supportsFSR2());
        assertTrue(info.supportsFSR3());
        assertTrue(info.supportsFSR4());
    }

    @Test
    @DisplayName("Constructor: no FSR support")
    void testConstructorNoSupport() {
        GPUInfo info = new GPUInfo(GPUInfo.VENDOR_UNKNOWN, "Unknown GPU", false, false, false, false);
        assertFalse(info.supportsFSR1());
        assertFalse(info.supportsFSR2());
        assertFalse(info.supportsFSR3());
        assertFalse(info.supportsFSR4());
    }

    // ========================================================================
    // getVendorName
    // ========================================================================

    @Test
    @DisplayName("getVendorName: returns correct vendor strings")
    void testGetVendorName() {
        assertEquals("NVIDIA", new GPUInfo(GPUInfo.VENDOR_NVIDIA, "", false, false, false, false).getVendorName());
        assertEquals("AMD", new GPUInfo(GPUInfo.VENDOR_AMD, "", false, false, false, false).getVendorName());
        assertEquals("Intel", new GPUInfo(GPUInfo.VENDOR_INTEL, "", false, false, false, false).getVendorName());
        assertEquals("Unknown", new GPUInfo(GPUInfo.VENDOR_UNKNOWN, "", false, false, false, false).getVendorName());
        assertEquals("Unknown", new GPUInfo(99, "", false, false, false, false).getVendorName());
    }

    // ========================================================================
    // getRecommendedFSRVersion
    // ========================================================================

    @Test
    @DisplayName("getRecommendedFSRVersion: prefers highest supported version")
    void testRecommendedFSRVersion() {
        assertEquals(4, new GPUInfo(1, "", true, true, true, true).getRecommendedFSRVersion());
        assertEquals(3, new GPUInfo(1, "", true, true, true, false).getRecommendedFSRVersion());
        assertEquals(2, new GPUInfo(1, "", true, true, false, false).getRecommendedFSRVersion());
        assertEquals(1, new GPUInfo(1, "", true, false, false, false).getRecommendedFSRVersion());
        assertEquals(0, new GPUInfo(1, "", false, false, false, false).getRecommendedFSRVersion());
    }

    @Test
    @DisplayName("getRecommendedFSRVersion: FSR4 only returns 4")
    void testRecommendedFSR4Only() {
        assertEquals(4, new GPUInfo(1, "", false, false, false, true).getRecommendedFSRVersion());
    }

    // ========================================================================
    // toString
    // ========================================================================

    @Test
    @DisplayName("toString: contains all relevant info")
    void testToString() {
        GPUInfo info = new GPUInfo(GPUInfo.VENDOR_AMD, "RX 7900 XTX", true, true, true, true);
        String str = info.toString();
        assertTrue(str.contains("AMD"), "toString should contain vendor name");
        assertTrue(str.contains("RX 7900 XTX"), "toString should contain device name");
        assertTrue(str.contains("FSR4=true"), "toString should show FSR4 support");
        assertTrue(str.contains("recommended=4"), "toString should show recommended version");
    }
}
