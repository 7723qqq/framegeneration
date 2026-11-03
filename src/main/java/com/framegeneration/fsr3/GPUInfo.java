package com.framegeneration.fsr3;

/**
 * @brief GPUInfo component for framegeneration
 * @details Provides functionality for the GPUInfo module.
 */
public class GPUInfo {

    public static final int VENDOR_UNKNOWN = 0;
    public static final int VENDOR_NVIDIA = 1;
    public static final int VENDOR_AMD = 2;
    public static final int VENDOR_INTEL = 3;

    private final int vendor;
    private final String deviceName;
    private final boolean supportsFSR1;
    private final boolean supportsFSR2;
    private final boolean supportsFSR3;
    private final boolean supportsFSR4;

    public GPUInfo(int vendor, String deviceName, boolean supportsFSR1, boolean supportsFSR2, boolean supportsFSR3, boolean supportsFSR4) {
        this.vendor = vendor;
        this.deviceName = deviceName;
        this.supportsFSR1 = supportsFSR1;
        this.supportsFSR2 = supportsFSR2;
        this.supportsFSR3 = supportsFSR3;
        this.supportsFSR4 = supportsFSR4;
    }

    public int getVendor() {
        return vendor;
    }

    public String getDeviceName() {
        return deviceName;
    }

    public boolean supportsFSR1() {
        return supportsFSR1;
    }

    public boolean supportsFSR2() {
        return supportsFSR2;
    }

    public boolean supportsFSR3() {
        return supportsFSR3;
    }

    public boolean supportsFSR4() {
        return supportsFSR4;
    }

    public String getVendorName() {
        switch (vendor) {
            case VENDOR_NVIDIA:
                return "NVIDIA";
            case VENDOR_AMD:
                return "AMD";
            case VENDOR_INTEL:
                return "Intel";
            default:
                return "Unknown";
        }
    }

    public int getRecommendedFSRVersion() {
        if (supportsFSR4) {
            return 4;
        } else if (supportsFSR3) {
            return 3;
        } else if (supportsFSR2) {
            return 2;
        } else if (supportsFSR1) {
            return 1;
        }
        return 0;
    }

    @Override
    public String toString() {
        return String.format("GPUInfo{vendor=%s, device='%s', FSR1=%b, FSR2=%b, FSR3=%b, FSR4=%b, recommended=%d}",
                getVendorName(), deviceName, supportsFSR1, supportsFSR2, supportsFSR3, supportsFSR4, getRecommendedFSRVersion());
    }
}
