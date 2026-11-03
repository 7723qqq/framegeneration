// fsr_jni_matrix_test_impl.cpp
// Lightweight standalone reimplementation of matrix utility functions for testing.
// Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production matrix utility functions.

#include <cstring>
#include <cmath>
#include <cstddef>
#include <limits>

namespace fsr3 {
namespace matrix_test {

static constexpr int EXPECTED_MATRIX_DIM = 16;
static constexpr float IDENTITY_EPSILON = 1e-6f;
static constexpr float ZERO_EPSILON = 1e-20f;

bool isValidMatrixDimension(const float* matrix, int count) {
    if (matrix == nullptr) return false;
    if (count <= 0) return false;
    if (count != EXPECTED_MATRIX_DIM) return false;
    return true;
}

bool isIdentityMatrix(const float* matrix, int count) {
    if (!isValidMatrixDimension(matrix, count)) return false;

    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float expected = (row == col) ? 1.0f : 0.0f;
            float actual = matrix[row * 4 + col];
            if (std::fabs(actual - expected) > IDENTITY_EPSILON) {
                return false;
            }
        }
    }
    return true;
}

bool isZeroMatrix(const float* matrix, int count) {
    if (!isValidMatrixDimension(matrix, count)) return false;

    for (int i = 0; i < count; ++i) {
        if (std::fabs(matrix[i]) > ZERO_EPSILON) {
            return false;
        }
    }
    return true;
}

bool matricesEqual(const float* a, const float* b, int count, float epsilon) {
    if (a == nullptr || b == nullptr) return false;
    if (count <= 0 || count != EXPECTED_MATRIX_DIM) return false;

    for (int i = 0; i < count; ++i) {
        if (std::fabs(a[i] - b[i]) > epsilon) {
            return false;
        }
    }
    return true;
}

}  // namespace matrix_test
}  // namespace fsr3