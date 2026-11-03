#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>

/**
 * Matrix capture system for FSR
 * 
 * Purpose: Capture and optimize view/projection matrices
 * Features:
 * 
 * Algorithm:
 * 1. Matrix validation
 * 2. Depth optimization
 * 3. Reverse-Z support
 * 4. Matrix composition
 */

namespace framegen {
namespace matrix {

/**
 * Matrix capture configuration
 */
struct MatrixConfig {
    bool enableValidation = true;      // Enable validation
    bool enableDepthOptimization = true; // Enable depth optimization
    float depthNear = 0.1f;            // Near plane
    float depthFar = 10000.0f;         // Far plane
    bool reverseZ = true;              // Use Reverse-Z
};

/**
 * Matrix capture state
 */
enum class MatrixCaptureState {
    NotCaptured,      // Not yet captured
    Capturing,        // Currently capturing
    Captured,         // Successfully captured
    Invalid           // Invalid state
};

/**
 * Matrix capture result
 */
struct MatrixCaptureResult {
    float viewMatrix[16] = {0};
    float projectionMatrix[16] = {0};
    float viewProjectionMatrix[16] = {0};
    float previousViewProjection[16] = {0};
    
    MatrixCaptureState state = MatrixCaptureState::NotCaptured;
    uint64_t captureFrame = 0;
    bool isValid = false;
};

/**
 * Matrix utility functions
 */
class MatrixUtils {
public:
    /**
     * Initialize matrix capture system
     */
    static void Initialize(const MatrixConfig& config = MatrixConfig());
    
    /**
     * Validate a 4x4 matrix
     * @param matrix 4x4 matrix array
     * @return true if valid
     */
    static bool ValidateMatrix(const float* matrix);
    
    /**
     * Multiply view and projection matrices
     * @param view View matrix
     * @param projection Projection matrix
     * @param[out] viewProjection Result matrix
     */
    static void MultiplyMatrices(const float* view, const float* projection, float* viewProjection);
    
    /**
     * Optimize depth matrix (Reverse-Z)
     * @param projection Projection matrix
     * @param nearPlane Near plane
     * @param farPlane Far plane
     */
    static void OptimizeDepthMatrix(float* projection, float nearPlane, float farPlane);
    
    /**
     * Check if matrices have changed significantly
     * @param current Current matrix
     * @param previous Previous matrix
     * @param threshold Change threshold
     * @return true if changed
     */
    static bool HasMatrixChanged(const float* current, const float* previous, float threshold = 0.001f);
    
    /**
     * Get current configuration
     */
    static const MatrixConfig& GetConfig() { return config_; }
    
private:
    static MatrixConfig config_;
};

/**
 * Matrix capture manager for FSR
 */
class MatrixCaptureManager {
public:
    /**
     * Get singleton instance
     */
    static MatrixCaptureManager& Instance() {
        static MatrixCaptureManager instance;
        return instance;
    }
    
    /**
     * Initialize the manager
     */
    void Initialize(const MatrixConfig& config = MatrixConfig());
    
    /**
     * Capture view and projection matrices
     * @param viewMatrix View matrix
     * @param projectionMatrix Projection matrix
     * @param frameId Frame ID
     * @return Capture result
     */
    MatrixCaptureResult CaptureMatrices(
        const float* viewMatrix,
        const float* projectionMatrix,
        uint64_t frameId
    );
    
    /**
     * Get previous view-projection matrix
     * @return Matrix array (16 floats)
     */
    const float* GetPreviousViewProjection() const;
    
    /**
     * Get current view-projection matrix
     * @return Matrix array (16 floats)
     */
    const float* GetCurrentViewProjection() const;
    
    /**
     * Reset captured matrices
     */
    void Reset();
    
    /**
     * Check if initialized
     */
    struct Stats {
        uint64_t totalCaptures = 0;
        uint64_t validCaptures = 0;
        uint64_t invalidCaptures = 0;
        uint64_t skippedFrames = 0;
        float averageChangeRate = 0.0f;
    };
    
    Stats GetStats() const { return stats_; }
    
    /**
     * Shutdown the manager
     */
    void Shutdown();

    /**
     * Print statistics
     */
    void PrintStats() const;
    
    /**
     * 
     */
    bool IsInitialized() const { return initialized_; }
    
private:
    MatrixCaptureManager() = default;
    ~MatrixCaptureManager() = default;

    MatrixCaptureManager(const MatrixCaptureManager&) = delete;
    MatrixCaptureManager& operator=(const MatrixCaptureManager&) = delete;
    
    mutable std::mutex mutex_;
    MatrixConfig config_;
    Stats stats_;
    
    MatrixCaptureResult lastCapture_;
    MatrixCaptureResult currentCapture_;
    
    bool initialized_ = false;
};

} // namespace matrix
} // namespace framegen
