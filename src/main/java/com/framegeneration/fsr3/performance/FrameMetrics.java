package com.framegeneration.fsr3.performance;

/**
 * Represents comprehensive frame-level performance metrics collected from GPU hardware counters.
 *
 * <p>This class provides detailed GPU performance data that can be used for:</p>
 * <ul>
 *   <li>GPU utilization analysis</li>
 *   <li>Frame time breakdown</li>
 *   <li>Memory bandwidth monitoring</li>
 *   <li>Shader compute unit efficiency tracking</li>
 *   <li>Texture cache performance evaluation</li>
 * </ul>
 *
 * <p><b>Integration with FSR3PerformanceHUD:</b></p>
 * <pre>{@code
 * // Future integration example:
 * FrameMetrics metrics = GPUPerfAPIHUD.getFrameMetrics();
 * if (metrics != null) {
 *     hud.displayGPUTime(metrics.getGpuTime());
 *     hud.displayCacheEfficiency(metrics.getTextureCacheHitRate());
 *     hud.displayMemoryPressure(metrics.getMemoryBandwidth());
 * }
 * }</pre>
 *
 * <p><b>Hardware Requirements:</b></p>
 * <ul>
 *   <li>AMD GPUs with GPUPerfAPI support (Radeon RX 5000+ series)</li>
 *   <li>GPUPerfAPIVK-x64.dll must be available</li>
 * </ul>
 *
 * @see CounterInfo
 * @see CounterResult
 * @see com.framegeneration.hud.FSR3PerformanceHUD
 * @since 2.0.0
 */
public class FrameMetrics {
    private final double gpuTime;
    private final double valuUtilization;
    private final double textureCacheHitRate;
    private final double memoryBandwidth;
    private final double shaderComputeUnits;
    private final long frameNumber;
    private final double timestamp;

    public FrameMetrics(double gpuTime, double valuUtilization, double textureCacheHitRate,
                        double memoryBandwidth, double shaderComputeUnits,
                        long frameNumber, double timestamp) {
        this.gpuTime = gpuTime;
        this.valuUtilization = valuUtilization;
        this.textureCacheHitRate = textureCacheHitRate;
        this.memoryBandwidth = memoryBandwidth;
        this.shaderComputeUnits = shaderComputeUnits;
        this.frameNumber = frameNumber;
        this.timestamp = timestamp;
    }

    public double getGpuTime() { return gpuTime; }
    public double getValuUtilization() { return valuUtilization; }
    public double getTextureCacheHitRate() { return textureCacheHitRate; }
    public double getMemoryBandwidth() { return memoryBandwidth; }
    public double getShaderComputeUnits() { return shaderComputeUnits; }
    public long getFrameNumber() { return frameNumber; }
    public double getTimestamp() { return timestamp; }

    @Override
    public String toString() {
        return String.format("FrameMetrics{gpuTime=%.3fms, valuUtil=%.1f%%, texCacheHit=%.1f%%, " +
                           "memBw=%.1fGB/s, scu=%.1f%%, frame=%d}",
                gpuTime, valuUtilization * 100, textureCacheHitRate * 100,
                memoryBandwidth, shaderComputeUnits * 100, frameNumber);
    }
}
