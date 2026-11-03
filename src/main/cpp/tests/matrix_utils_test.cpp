// matrix_utils_test.cpp
// Unit tests for MatrixUtils pure-logic functions.
// Tests matrix validation, 4x4 multiplication, change detection,
// and depth matrix optimization — all pure-logic paths with no
// Vulkan/GL/JNI runtime deps.
//
// Forward-declares the MatrixUtils functions to avoid pulling in
// matrix_capture.h (which includes fsr3_logging.h → platform headers).
// The actual implementation is provided by matrix_utils_test_impl.cpp
// — a lightweight standalone copy of the production MatrixUtils functions.

#include <gtest/gtest.h>
#include <cmath>
#include <cstring>
#include <limits>

// ============================================================================
// Forward declarations — functions under test
// ============================================================================
namespace framegen {
namespace matrix_test {

// Matrix validation
bool validateMatrix(const float* matrix);
bool isMatrixValid(const float* matrix);

// 4x4 matrix multiplication
void multiplyMatrices(const float* view, const float* projection, float* viewProjection);

// Matrix change detection
bool hasMatrixChanged(const float* current, const float* previous, float threshold = 0.001f);

// Depth matrix optimization (Reverse-Z)
void optimizeDepthMatrix(float* projection, float nearPlane, float farPlane, bool reverseZ);

}  // namespace matrix_test
}  // namespace framegen

namespace {

// ============================================================================
// Matrix Validation
// ============================================================================

TEST(MatrixUtilsValidateTest, NullMatrixReturnsFalse) {
    EXPECT_FALSE(framegen::matrix_test::validateMatrix(nullptr));
}

TEST(MatrixUtilsValidateTest, IdentityMatrixIsValid) {
    float identity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    EXPECT_TRUE(framegen::matrix_test::validateMatrix(identity));
}

TEST(MatrixUtilsValidateTest, ArbitraryMatrixIsValid) {
    // Non-singular arbitrary matrix: the top-left 3x3 determinant is -4.
    // (The previous values 1..16 form a rank-3 matrix with zero determinant,
    // which validateMatrix correctly rejects as degenerate.)
    float matrix[16] = {
        1.0f, 2.0f, 3.0f, 4.0f,
        5.0f, 6.0f, 7.0f, 8.0f,
        9.0f, 10.0f, 12.0f, 15.0f,
        13.0f, 14.0f, 16.0f, 18.0f
    };
    EXPECT_TRUE(framegen::matrix_test::validateMatrix(matrix));
}

TEST(MatrixUtilsValidateTest, MatrixWithNaNIsInvalid) {
    float matrix[16] = {0};
    matrix[5] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(framegen::matrix_test::validateMatrix(matrix));
}

TEST(MatrixUtilsValidateTest, MatrixWithInfIsInvalid) {
    float matrix[16] = {0};
    matrix[3] = std::numeric_limits<float>::infinity();
    EXPECT_FALSE(framegen::matrix_test::validateMatrix(matrix));
}

TEST(MatrixUtilsValidateTest, MatrixWithNegInfIsInvalid) {
    float matrix[16] = {0};
    matrix[7] = -std::numeric_limits<float>::infinity();
    EXPECT_FALSE(framegen::matrix_test::validateMatrix(matrix));
}

TEST(MatrixUtilsValidateTest, ZeroMatrixWithSmallDeterminant) {
    // All-zero matrix has determinant 0 — should be invalid
    float zero[16] = {0};
    EXPECT_FALSE(framegen::matrix_test::validateMatrix(zero));
}

TEST(MatrixUtilsValidateTest, SingularMatrix) {
    // Two rows identical => determinant 0
    float singular[16] = {
        1.0f, 2.0f, 3.0f, 4.0f,
        1.0f, 2.0f, 3.0f, 4.0f,
        9.0f, 10.0f, 11.0f, 12.0f,
        13.0f, 14.0f, 15.0f, 16.0f
    };
    EXPECT_FALSE(framegen::matrix_test::validateMatrix(singular));
}

// ============================================================================
// 4x4 Matrix Multiplication
// ============================================================================

TEST(MatrixUtilsMultiplyTest, IdentityTimesIdentity) {
    float identity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    float result[16] = {0};
    framegen::matrix_test::multiplyMatrices(identity, identity, result);
    for (int i = 0; i < 16; ++i) {
        EXPECT_FLOAT_EQ(result[i], identity[i]);
    }
}

TEST(MatrixUtilsMultiplyTest, NullViewPointer) {
    float proj[16] = {0};
    float result[16] = {0};
    // Should not crash; result should remain zero
    framegen::matrix_test::multiplyMatrices(nullptr, proj, result);
    for (int i = 0; i < 16; ++i) {
        EXPECT_FLOAT_EQ(result[i], 0.0f);
    }
}

TEST(MatrixUtilsMultiplyTest, NullProjectionPointer) {
    float view[16] = {0};
    float result[16] = {0};
    framegen::matrix_test::multiplyMatrices(view, nullptr, result);
    for (int i = 0; i < 16; ++i) {
        EXPECT_FLOAT_EQ(result[i], 0.0f);
    }
}

TEST(MatrixUtilsMultiplyTest, NullResultPointer) {
    float view[16] = {0};
    float proj[16] = {0};
    // Should not crash
    framegen::matrix_test::multiplyMatrices(view, proj, nullptr);
}

TEST(MatrixUtilsMultiplyTest, KnownValues) {
    // Simple translation matrix
    float view[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 2.0f, 3.0f, 1.0f
    };
    float proj[16] = {
        2.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 2.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 2.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    float expected[16] = {
        2.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 2.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 2.0f, 0.0f,
        2.0f, 4.0f, 6.0f, 1.0f
    };
    float result[16] = {0};
    framegen::matrix_test::multiplyMatrices(view, proj, result);
    for (int i = 0; i < 16; ++i) {
        EXPECT_FLOAT_EQ(result[i], expected[i]);
    }
}

TEST(MatrixUtilsMultiplyTest, MultiplyByZeroMatrix) {
    float view[16] = {
        1.0f, 2.0f, 3.0f, 4.0f,
        5.0f, 6.0f, 7.0f, 8.0f,
        9.0f, 10.0f, 11.0f, 12.0f,
        13.0f, 14.0f, 15.0f, 16.0f
    };
    float zero[16] = {0};
    float result[16] = {0};
    framegen::matrix_test::multiplyMatrices(view, zero, result);
    for (int i = 0; i < 16; ++i) {
        EXPECT_FLOAT_EQ(result[i], 0.0f);
    }
}

// ============================================================================
// Matrix Change Detection
// ============================================================================

TEST(MatrixUtilsChangedTest, NullCurrentReturnsTrue) {
    float prev[16] = {0};
    EXPECT_TRUE(framegen::matrix_test::hasMatrixChanged(nullptr, prev));
}

TEST(MatrixUtilsChangedTest, NullPreviousReturnsTrue) {
    float curr[16] = {0};
    EXPECT_TRUE(framegen::matrix_test::hasMatrixChanged(curr, nullptr));
}

TEST(MatrixUtilsChangedTest, IdenticalMatricesNotChanged) {
    float a[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    float b[16];
    std::memcpy(b, a, sizeof(a));
    EXPECT_FALSE(framegen::matrix_test::hasMatrixChanged(a, b));
}

TEST(MatrixUtilsChangedTest, DifferentMatricesChanged) {
    float a[16] = {0};
    float b[16] = {0};
    a[0] = 1.0f;
    EXPECT_TRUE(framegen::matrix_test::hasMatrixChanged(a, b));
}

TEST(MatrixUtilsChangedTest, SmallChangeWithinThreshold) {
    float a[16] = {0};
    float b[16] = {0};
    a[0] = 0.0005f;  // Less than default threshold 0.001f
    EXPECT_FALSE(framegen::matrix_test::hasMatrixChanged(a, b));
}

TEST(MatrixUtilsChangedTest, SmallChangeAboveThreshold) {
    float a[16] = {0};
    float b[16] = {0};
    a[0] = 0.005f;  // Greater than default threshold 0.001f
    EXPECT_TRUE(framegen::matrix_test::hasMatrixChanged(a, b));
}

TEST(MatrixUtilsChangedTest, CustomThreshold) {
    float a[16] = {0};
    float b[16] = {0};
    a[0] = 0.5f;
    // With threshold 1.0f, the change is within bounds
    EXPECT_FALSE(framegen::matrix_test::hasMatrixChanged(a, b, 1.0f));
    // With stricter threshold, it's a change
    EXPECT_TRUE(framegen::matrix_test::hasMatrixChanged(a, b, 0.1f));
}

TEST(MatrixUtilsChangedTest, MaxDiffAccumulation) {
    float a[16] = {0};
    float b[16] = {0};
    // Small changes across many elements
    for (int i = 0; i < 16; ++i) {
        a[i] = 0.0001f;
    }
    // Each individual diff is 0.0001f, below threshold 0.001f
    EXPECT_FALSE(framegen::matrix_test::hasMatrixChanged(a, b));
}

// ============================================================================
// Depth Matrix Optimization (Reverse-Z)
// ============================================================================

TEST(MatrixUtilsDepthTest, ReverseZModifiesProjection) {
    // Standard perspective projection matrix
    float proj[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, -1.0f, 0.0f
    };
    float original[16];
    std::memcpy(original, proj, sizeof(original));

    framegen::matrix_test::optimizeDepthMatrix(proj, 0.1f, 1000.0f, true);

    // Reverse-Z should produce different values
    bool anyChanged = false;
    for (int i = 0; i < 16; ++i) {
        if (std::fabs(proj[i] - original[i]) > 1e-6f) {
            anyChanged = true;
            break;
        }
    }
    EXPECT_TRUE(anyChanged);
}

TEST(MatrixUtilsDepthTest, NonReverseZUnchanged) {
    float proj[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, -1.0f, 0.0f
    };
    float original[16];
    std::memcpy(original, proj, sizeof(original));

    framegen::matrix_test::optimizeDepthMatrix(proj, 0.1f, 1000.0f, false);

    for (int i = 0; i < 16; ++i) {
        EXPECT_FLOAT_EQ(proj[i], original[i]);
    }
}

TEST(MatrixUtilsDepthTest, NullProjectionNoCrash) {
    framegen::matrix_test::optimizeDepthMatrix(nullptr, 0.1f, 1000.0f, true);
}

TEST(MatrixUtilsDepthTest, NearFarPlaneValues) {
    float proj[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 2.0f, 0.0f,
        0.0f, 0.0f, -1.0f, 0.0f
    };
    // Original values
    float origA = proj[10];  // = 2.0
    float origB = proj[14];  // = -1.0

    framegen::matrix_test::optimizeDepthMatrix(proj, 0.1f, 1000.0f, true);

    // After Reverse-Z: A = far / (far - near) = 1000 / 999.9 ≈ 1.0001
    // B = -(far * near) / (far - near) = -(1000 * 0.1) / 999.9 ≈ -0.10001
    // But the signs of proj[10] and proj[14] are also flipped first
    // The implementation first flips both signs, then assigns A and B
    // So: proj[10] = 1000/999.9 ≈ 1.0001 (positive)
    //     proj[14] = -(1000*0.1)/999.9 ≈ -0.10001 (negative)
    EXPECT_NE(proj[10], origA);
    EXPECT_NE(proj[14], origB);
    EXPECT_GT(proj[10], 0.0f);
    EXPECT_LT(proj[14], 0.0f);
}

}  // namespace