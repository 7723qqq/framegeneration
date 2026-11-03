// matrix_utils_test_impl.cpp
// Lightweight standalone reimplementation of MatrixUtils functions for testing.
// Pure logic: no Vulkan, no GL, no JNI runtime deps.
// Must be kept in sync with the production MatrixUtils functions in matrix_capture.cpp.

#include <cmath>
#include <cstring>
#include <cstddef>
#include <limits>

namespace framegen {
namespace matrix_test {

// ============================================================================
// Matrix validation — matches production MatrixUtils::ValidateMatrix
// ============================================================================

bool validateMatrix(const float* matrix) {
    if (!matrix) return false;

    // Check for NaN and Inf
    for (int i = 0; i < 16; ++i) {
        if (std::isnan(matrix[i]) || std::isinf(matrix[i])) {
            return false;
        }
    }

    // Calculate determinant (3x3 submatrix from top-left)
    float det = matrix[0] * (matrix[5] * matrix[10] - matrix[6] * matrix[9])
              - matrix[1] * (matrix[4] * matrix[10] - matrix[6] * matrix[8])
              + matrix[2] * (matrix[4] * matrix[9] - matrix[5] * matrix[8]);

    constexpr float DET_EPSILON = 1e-6f;
    if (std::abs(det) < DET_EPSILON) {
        return false;
    }

    return true;
}

bool isMatrixValid(const float* matrix) {
    return validateMatrix(matrix);
}

// ============================================================================
// 4x4 matrix multiplication — matches production MatrixUtils::MultiplyMatrices
// ============================================================================

void multiplyMatrices(const float* view, const float* projection, float* viewProjection) {
    if (!view || !projection || !viewProjection) {
        return;
    }

    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += view[row * 4 + k] * projection[k * 4 + col];
            }
            viewProjection[row * 4 + col] = sum;
        }
    }
}

// ============================================================================
// Matrix change detection — matches production MatrixUtils::HasMatrixChanged
// ============================================================================

bool hasMatrixChanged(const float* current, const float* previous, float threshold) {
    if (!current || !previous) return true;

    for (int i = 0; i < 16; ++i) {
        float diff = std::abs(current[i] - previous[i]);
        if (diff > threshold) {
            return true;
        }
    }

    return false;
}

// ============================================================================
// Depth matrix optimization — matches production MatrixUtils::OptimizeDepthMatrix
// ============================================================================

void optimizeDepthMatrix(float* projection, float nearPlane, float farPlane, bool reverseZ) {
    if (!projection) {
        return;
    }

    if (reverseZ) {
        // Flip Z sign
        projection[10] = -projection[10];
        projection[14] = -projection[14];

        float A = farPlane / (farPlane - nearPlane);
        float B = -(farPlane * nearPlane) / (farPlane - nearPlane);

        projection[10] = A;
        projection[14] = B;
    }
}

}  // namespace matrix_test
}  // namespace framegen