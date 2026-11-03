#include "matrix_capture.h"
#include "fsr3_logging.h"
#include <cmath>
#include <algorithm>

namespace framegen {
namespace matrix {

MatrixConfig MatrixUtils::config_;

void MatrixUtils::Initialize(const MatrixConfig& config) {
    config_ = config;
    
    LOG_INFO("=== MatrixUtils Initialized ===");
    LOG_INFO("  Enable Validation: %s", config_.enableValidation ? "true" : "false");
    LOG_INFO("  Enable Depth Optimization: %s", config_.enableDepthOptimization ? "true" : "false");
    LOG_INFO("  Near Plane: %.2f", config_.depthNear);
    LOG_INFO("  Far Plane: %.2f", config_.depthFar);
    LOG_INFO("  Reverse-Z: %s", config_.reverseZ ? "enabled" : "disabled");
}

bool MatrixUtils::ValidateMatrix(const float* matrix) {
    if (!matrix) return false;
    
    // Check for NaN and Inf
    for (int i = 0; i < 16; i++) {
        if (std::isnan(matrix[i]) || std::isinf(matrix[i])) {
            LOG_ERROR("Matrix element %d has NaN/Inf", i);
            return false;
        }
    }
    
    // Calculate determinant
    float det = matrix[0] * (matrix[5] * matrix[10] - matrix[6] * matrix[9])
              - matrix[1] * (matrix[4] * matrix[10] - matrix[6] * matrix[8])
              + matrix[2] * (matrix[4] * matrix[9] - matrix[5] * matrix[8]);
    
    if (std::abs(det) < 1e-6f) {
        LOG_WARNING("Determinant too small: det=%.2e", det);
        return false;
    }
    
    return true;
}

void MatrixUtils::MultiplyMatrices(const float* view, const float* projection, float* viewProjection) {
    if (!view || !projection || !viewProjection) {
        LOG_ERROR("Invalid matrix pointers");
        return;
    }
    
    // 4x4 multiplication
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++) {
                sum += view[row * 4 + k] * projection[k * 4 + col];
            }
            viewProjection[row * 4 + col] = sum;
        }
    }
}

void MatrixUtils::OptimizeDepthMatrix(float* projection, float nearPlane, float farPlane) {
    if (!projection) {
        LOG_ERROR("Invalid projection matrix pointer");
        return;
    }
    
    // Reverse-Z optimization
    // Remap depth from [0, 1] to [1, 0]
    if (config_.reverseZ) {

        projection[10] = -projection[10];  // Flip Z
        projection[14] = -projection[14];

        float A = farPlane / (farPlane - nearPlane);
        float B = -(farPlane * nearPlane) / (farPlane - nearPlane);
        
        projection[10] = A;
        projection[14] = B;
    }
}

bool MatrixUtils::HasMatrixChanged(const float* current, const float* previous, float threshold) {
    if (!current || !previous) return true;
    
    float maxDiff = 0.0f;
    
    for (int i = 0; i < 16; i++) {
        float diff = std::abs(current[i] - previous[i]);
        maxDiff = std::max(maxDiff, diff);
        
        if (diff > threshold) {
            return true;
        }
    }
    
    LOG_DEBUG("Matrix unchanged: maxDiff=%.6f (threshold=%.6f)", maxDiff, threshold);
    return false;
}

// ========== MatrixCaptureManager  ==========

void MatrixCaptureManager::Initialize(const MatrixConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        LOG_WARNING("Already initialized");
        return;
    }
    
    config_ = config;
    MatrixUtils::Initialize(config);

    lastCapture_ = MatrixCaptureResult();
    currentCapture_ = MatrixCaptureResult();
    
    stats_ = Stats();
    
    initialized_ = true;
    
    LOG_INFO("MatrixCaptureManager initialized");
}

MatrixCaptureResult MatrixCaptureManager::CaptureMatrices(
    const float* viewMatrix,
    const float* projectionMatrix,
    uint64_t frameId
) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    MatrixCaptureResult result;
    stats_.totalCaptures++;

    if (!viewMatrix || !projectionMatrix) {
        LOG_ERROR("Invalid matrix pointers");
        result.state = MatrixCaptureState::Invalid;
        stats_.invalidCaptures++;
        return result;
    }

    if (config_.enableValidation) {
        if (!MatrixUtils::ValidateMatrix(viewMatrix)) {
            LOG_ERROR("View matrix validation failed");
            result.state = MatrixCaptureState::Invalid;
            stats_.invalidCaptures++;
            return result;
        }
        
        if (!MatrixUtils::ValidateMatrix(projectionMatrix)) {
            LOG_ERROR("Projection matrix validation failed");
            result.state = MatrixCaptureState::Invalid;
            stats_.invalidCaptures++;
            return result;
        }
    }

    std::memcpy(result.viewMatrix, viewMatrix, sizeof(float) * 16);
    std::memcpy(result.projectionMatrix, projectionMatrix, sizeof(float) * 16);

    MatrixUtils::MultiplyMatrices(viewMatrix, projectionMatrix, result.viewProjectionMatrix);

    if (config_.enableDepthOptimization) {
        MatrixUtils::OptimizeDepthMatrix(result.projectionMatrix, 
                                        config_.depthNear, 
                                        config_.depthFar);
    }

    if (lastCapture_.state == MatrixCaptureState::Captured) {
        std::memcpy(result.previousViewProjection, lastCapture_.viewProjectionMatrix, sizeof(float) * 16);
        result.isValid = true;

        bool changed = MatrixUtils::HasMatrixChanged(
            result.viewProjectionMatrix, 
            lastCapture_.viewProjectionMatrix
        );
        
        if (!changed) {
            LOG_DEBUG("Matrix unchanged, skipping frame");
            stats_.skippedFrames++;
        }
    } else {
        // Initialize identity matrix for first frame
        std::memset(result.previousViewProjection, 0, sizeof(float) * 16);
        result.previousViewProjection[0] = 1.0f;
        result.previousViewProjection[5] = 1.0f;
        result.previousViewProjection[10] = 1.0f;
        result.previousViewProjection[15] = 1.0f;
        result.isValid = false;  // First frame is invalid
    }
    
    result.state = MatrixCaptureState::Captured;
    result.captureFrame = frameId;

    if (result.isValid) {
        stats_.validCaptures++;
    }
    
    // Update last capture
    lastCapture_ = result;
    currentCapture_ = result;
    
    LOG_DEBUG("[OK] Captured frame %llu (valid=%s)", 
             frameId, result.isValid ? "true" : "false");
    
    return result;
}

const float* MatrixCaptureManager::GetPreviousViewProjection() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (lastCapture_.state == MatrixCaptureState::Captured) {
        return lastCapture_.previousViewProjection;
    }
    
    return nullptr;
}

const float* MatrixCaptureManager::GetCurrentViewProjection() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (currentCapture_.state == MatrixCaptureState::Captured) {
        return currentCapture_.viewProjectionMatrix;
    }
    
    return nullptr;
}

void MatrixCaptureManager::Reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    lastCapture_ = MatrixCaptureResult();
    currentCapture_ = MatrixCaptureResult();
    stats_ = Stats();
    
    LOG_INFO("MatrixCaptureManager reset");
}

void MatrixCaptureManager::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    initialized_ = false;
    LOG_INFO("MatrixCaptureManager shutdown complete");
}

void MatrixCaptureManager::PrintStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    LOG_INFO("=== MatrixCaptureManager Stats ===");
    LOG_INFO("   Total Captures: %llu", stats_.totalCaptures);
    LOG_INFO("   Valid: %llu", stats_.validCaptures);
    LOG_INFO("   Invalid: %llu", stats_.invalidCaptures);
    LOG_INFO("   Skipped: %llu", stats_.skippedFrames);
    
    if (stats_.totalCaptures > 0) {
        float validRate = static_cast<float>(stats_.validCaptures) / stats_.totalCaptures * 100.0f;
        LOG_INFO("   Valid Rate: %.1f%%", validRate);
    }
}

} // namespace matrix
} // namespace framegen
