package com.framegeneration.fsr3.performance;

/**
 * Represents a single measurement result from a GPU performance counter.
 *
 * <p>CounterResult contains both the raw measured value and metadata about how to interpret it:</p>
 * <ul>
 *   <li>Counter name for identification</li>
 *   <li>Raw numeric value</li>
 *   <li>Unit of measurement</li>
 *   <li>Usage type for proper formatting</li>
 * </ul>
 *
 * <p><b>Automatic Formatting:</b></p>
 * <pre>{@code
 * CounterResult result = new CounterResult("VRAM Usage", 2147483648.0, "bytes", CounterResult.USAGE_TYPE_BYTES);
 * System.out.println(result.getFormattedValue()); // Output: "2.00 GB"
 *
 * CounterResult gpuTime = new CounterResult("GPU Frame Time", 8.5, "ms", CounterResult.USAGE_TYPE_MILLISECONDS);
 * System.out.println(gpuTime.getFormattedValue()); // Output: "8.500 ms"
 *
 * CounterResult utilization = new CounterResult("VALU Util", 0.85, "", CounterResult.USAGE_TYPE_PERCENTAGE);
 * System.out.println(utilization.getFormattedValue()); // Output: "85.00%"
 * }</pre>
 *
 * <p><b>Supported Usage Types:</b></p>
 * <table border="1">
 * <tr><th>Type</th><th>Constant</th><th>Example Output</th></tr>
 * <tr><td>Percentage</td><td>USAGE_TYPE_PERCENTAGE</td><td>85.00%</td></tr>
 * <tr><td>Milliseconds</td><td>USAGE_TYPE_MILLISECONDS</td><td>8.500 ms</td></tr>
 * <tr><td>Nanoseconds</td><td>USAGE_TYPE_NANOSECONDS</td><td>8500000 ns</td></tr>
 * <tr><td>Bytes</td><td>USAGE_TYPE_BYTES</td><td>2.00 GB</td></tr>
 * <tr><td>Kilobytes</td><td>USAGE_TYPE_KILOBYTES</td><td>2048.00 KB</td></tr>
 * <tr><td>Cycles</td><td>USAGE_TYPE_CYCLES</td><td>1.50 GCycles</td></tr>
 * <tr><td>Items</td><td>USAGE_TYPE_ITEMS</td><td>1.50 M</td></tr>
 * <tr><td>Ratio</td><td>USAGE_TYPE_RATIO</td><td>0.85</td></tr>
 * </table>
 *
 * @see CounterInfo
 * @see FrameMetrics
 * @since 2.0.0
 */
public class CounterResult {
    private final String name;
    private final double value;
    private final String unit;
    private final int usageType;

    public static final int USAGE_TYPE_RATIO = 0;
    public static final int USAGE_TYPE_PERCENTAGE = 1;
    public static final int USAGE_TYPE_CYCLES = 2;
    public static final int USAGE_TYPE_MILLISECONDS = 3;
    public static final int USAGE_TYPE_BYTES = 4;
    public static final int USAGE_TYPE_ITEMS = 5;
    public static final int USAGE_TYPE_KILOBYTES = 6;
    public static final int USAGE_TYPE_NANOSECONDS = 7;

    public CounterResult(String name, double value, String unit, int usageType) {
        this.name = name;
        this.value = value;
        this.unit = unit;
        this.usageType = usageType;
    }

    public String getName() { return name; }
    public double getValue() { return value; }
    public String getUnit() { return unit; }
    public int getUsageType() { return usageType; }

    public String getFormattedValue() {
        switch (usageType) {
            case USAGE_TYPE_PERCENTAGE:
                return String.format("%.2f%%", value * 100);
            case USAGE_TYPE_MILLISECONDS:
                return String.format("%.3f ms", value);
            case USAGE_TYPE_NANOSECONDS:
                return String.format("%.0f ns", value);
            case USAGE_TYPE_BYTES:
                if (value >= 1024 * 1024 * 1024) {
                    return String.format("%.2f GB", value / (1024 * 1024 * 1024));
                } else if (value >= 1024 * 1024) {
                    return String.format("%.2f MB", value / (1024 * 1024));
                } else if (value >= 1024) {
                    return String.format("%.2f KB", value / 1024);
                }
                return String.format("%.0f B", value);
            case USAGE_TYPE_KILOBYTES:
                return String.format("%.2f KB", value);
            case USAGE_TYPE_CYCLES:
                if (value >= 1000000000) {
                    return String.format("%.2f GCycles", value / 1000000000);
                } else if (value >= 1000000) {
                    return String.format("%.2f MCycles", value / 1000000);
                }
                return String.format("%.0f Cycles", value);
            case USAGE_TYPE_ITEMS:
                if (value >= 1000000) {
                    return String.format("%.2f M", value / 1000000);
                } else if (value >= 1000) {
                    return String.format("%.2f K", value / 1000);
                }
                return String.format("%.0f", value);
            default:
                return String.format("%.2f", value);
        }
    }

    @Override
    public String toString() {
        return String.format("%s: %s %s", name, getFormattedValue(), unit);
    }
}
