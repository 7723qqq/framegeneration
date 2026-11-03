package com.framegeneration.fsr3.performance;

/**
 * Metadata descriptor for GPU performance counters available through GPUPerfAPI.
 *
 * <p>CounterInfo provides static information about a performance counter including:</p>
 * <ul>
 *   <li>Counter identification (index, name)</li>
 *   <li>Human-readable description</li>
 *   <li>Data type (floating point vs integer)</li>
 *   <li>Usage semantics (percentage, milliseconds, bytes, etc.)</li>
 * </ul>
 *
 * <p><b>Usage Example:</b></p>
 * <pre>{@code
 * // Query available counters
 * CounterInfo[] counters = GPUPerfAPIHUD.getAvailableCounters();
 * for (CounterInfo counter : counters) {
 *     System.out.println(counter.getName() + ": " + counter.getDescription());
 *     System.out.println("  Type: " + counter.getDataTypeName());
 *     System.out.println("  Units: " + counter.getUsageTypeName());
 * }
 * }</pre>
 *
 * <p><b>Common Counter Types:</b></p>
 * <ul>
 *   <li><b>GPU Time:</b> Milliseconds, measures total GPU frame time</li>
 *   <li><b>VALU Utilization:</b> Percentage, Vector Arithmetic Logic Unit usage</li>
 *   <li><b>Texture Cache Hit Rate:</b> Ratio, L2 cache efficiency</li>
 *   <li><b>Memory Bandwidth:</b> Bytes/seconds, VRAM throughput</li>
 *   <li><b>Shader Core Clock:</b> Megahertz, current GPU frequency</li>
 * </ul>
 *
 * @see CounterResult
 * @see FrameMetrics
 * @since 2.0.0
 */
public class CounterInfo {
    private final int index;
    private final String name;
    private final String description;
    private final int dataType;
    private final int usageType;

    public static final int DATA_TYPE_FLOAT64 = 0;
    public static final int DATA_TYPE_UINT64 = 1;

    public CounterInfo(int index, String name, String description, int dataType, int usageType) {
        this.index = index;
        this.name = name;
        this.description = description;
        this.dataType = dataType;
        this.usageType = usageType;
    }

    public int getIndex() { return index; }
    public String getName() { return name; }
    public String getDescription() { return description; }
    public int getDataType() { return dataType; }
    public int getUsageType() { return usageType; }

    public String getDataTypeName() {
        switch (dataType) {
            case DATA_TYPE_FLOAT64: return "float64";
            case DATA_TYPE_UINT64: return "uint64";
            default: return "unknown";
        }
    }

    public String getUsageTypeName() {
        switch (usageType) {
            case CounterResult.USAGE_TYPE_RATIO: return "ratio";
            case CounterResult.USAGE_TYPE_PERCENTAGE: return "percentage";
            case CounterResult.USAGE_TYPE_CYCLES: return "cycles";
            case CounterResult.USAGE_TYPE_MILLISECONDS: return "milliseconds";
            case CounterResult.USAGE_TYPE_BYTES: return "bytes";
            case CounterResult.USAGE_TYPE_ITEMS: return "items";
            case CounterResult.USAGE_TYPE_KILOBYTES: return "kilobytes";
            case CounterResult.USAGE_TYPE_NANOSECONDS: return "nanoseconds";
            default: return "unknown";
        }
    }

    @Override
    public String toString() {
        return String.format("CounterInfo{index=%d, name='%s', type=%s, usage=%s}",
                index, name, getDataTypeName(), getUsageTypeName());
    }
}
