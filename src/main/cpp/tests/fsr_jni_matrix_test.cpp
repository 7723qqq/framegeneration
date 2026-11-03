// fsr_jni_matrix_test.cpp
// Unit tests for MVP matrix operations.
// Tests matrix identity checking, dimension validation (16 floats),
// and zero matrix detection — all pure-logic paths with no JNI/Vulkan/GL runtime deps.
//
// Forward-declares the helper functions to avoid pulling in fsr_jni_base.h
// (which would bring JNI, Vulkan, and GL headers). The actual implementation
// is provided by fsr_jni_matrix_test_impl.cpp — a lightweight standalone copy
// of the production matrix utility functions.

#include <gtest/gtest.h>
#include <cmath>
#include <cstring>
#include <limits>

// Forward-declare functions under test
namespace fsr3 {
namespace matrix_test {

// Matrix dimension validation
bool isValidMatrixDimension(const float* matrix, int count);

// Identity matrix check
bool isIdentityMatrix(const float* matrix, int count);

// Zero matrix detection
bool isZeroMatrix(const float* matrix, int count);

// Matrix equality with tolerance
bool matricesEqual(const float* a, const float* b, int count, float epsilon = 1e-6f);

}  // namespace matrix_test
}  // namespace fsr3

namespace {

// ============================================================================
// Matrix Dimension Validation
// ============================================================================

TEST(MatrixDimensionTest, Valid16FloatMatrix) {
    float matrix[16] = {0};
    EXPECT_TRUE(fsr3::matrix_test::isValidMatrixDimension(matrix, 16));
}

TEST(MatrixDimensionTest, InvalidNullMatrix) {
    EXPECT_FALSE(fsr3::matrix_test::isValidMatrixDimension(nullptr, 16));
}

TEST(MatrixDimensionTest, InvalidZeroCount) {
    float matrix[16] = {0};
    EXPECT_FALSE(fsr3::matrix_test::isValidMatrixDimension(matrix, 0));
}

TEST(MatrixDimensionTest, InvalidNegativeCount) {
    float matrix[16] = {0};
    EXPECT_FALSE(fsr3::matrix_test::isValidMatrixDimension(matrix, -1));
}

TEST(MatrixDimensionTest, InvalidNon16Count) {
    float matrix[4] = {0};
    EXPECT_FALSE(fsr3::matrix_test::isValidMatrixDimension(matrix, 4));
    EXPECT_FALSE(fsr3::matrix_test::isValidMatrixDimension(matrix, 9));
    EXPECT_FALSE(fsr3::matrix_test::isValidMatrixDimension(matrix, 25));
}

TEST(MatrixDimensionTest, ValidOnly16) {
    float matrix[16] = {0};
    float matrix4x4[16] = {1.0f};
    EXPECT_TRUE(fsr3::matrix_test::isValidMatrixDimension(matrix, 16));
    EXPECT_TRUE(fsr3::matrix_test::isValidMatrixDimension(matrix4x4, 16));
}

// ============================================================================
// Identity Matrix Check
// ============================================================================

TEST(IdentityMatrixTest, IdentityIsIdentity) {
    float identity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    EXPECT_TRUE(fsr3::matrix_test::isIdentityMatrix(identity, 16));
}

TEST(IdentityMatrixTest, ZeroMatrixIsNotIdentity) {
    float zero[16] = {0};
    EXPECT_FALSE(fsr3::matrix_test::isIdentityMatrix(zero, 16));
}

TEST(IdentityMatrixTest, NonIdentityMatrix) {
    float nonIdentity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 2.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    EXPECT_FALSE(fsr3::matrix_test::isIdentityMatrix(nonIdentity, 16));
}

TEST(IdentityMatrixTest, NearIdentityWithinTolerance) {
    float nearIdentity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f + 1e-7f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    // Should be identity within default epsilon
    EXPECT_TRUE(fsr3::matrix_test::isIdentityMatrix(nearIdentity, 16));
}

TEST(IdentityMatrixTest, NullIsNotIdentity) {
    EXPECT_FALSE(fsr3::matrix_test::isIdentityMatrix(nullptr, 16));
}

TEST(IdentityMatrixTest, WrongDimensionIsNotIdentity) {
    float identity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    EXPECT_FALSE(fsr3::matrix_test::isIdentityMatrix(identity, 4));
}

// ============================================================================
// Zero Matrix Detection
// ============================================================================

TEST(ZeroMatrixTest, AllZeroIsZero) {
    float zero[16] = {0};
    EXPECT_TRUE(fsr3::matrix_test::isZeroMatrix(zero, 16));
}

TEST(ZeroMatrixTest, IdentityIsNotZero) {
    float identity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    EXPECT_FALSE(fsr3::matrix_test::isZeroMatrix(identity, 16));
}

TEST(ZeroMatrixTest, SingleNonZeroIsNotZero) {
    float almostZero[16] = {0};
    almostZero[0] = 1e-10f;
    EXPECT_FALSE(fsr3::matrix_test::isZeroMatrix(almostZero, 16));
}

TEST(ZeroMatrixTest, NullIsNotZero) {
    EXPECT_FALSE(fsr3::matrix_test::isZeroMatrix(nullptr, 16));
}

TEST(ZeroMatrixTest, WrongDimensionIsNotZero) {
    float zero[4] = {0};
    EXPECT_FALSE(fsr3::matrix_test::isZeroMatrix(zero, 4));
}

TEST(ZeroMatrixTest, NegativeValuesAreNotZero) {
    float negative[16] = {0};
    negative[5] = -0.001f;
    EXPECT_FALSE(fsr3::matrix_test::isZeroMatrix(negative, 16));
}

// ============================================================================
// Matrix Equality
// ============================================================================

TEST(MatrixEqualityTest, SameMatricesEqual) {
    float a[16] = {
        1.0f, 2.0f, 3.0f, 4.0f,
        5.0f, 6.0f, 7.0f, 8.0f,
        9.0f, 10.0f, 11.0f, 12.0f,
        13.0f, 14.0f, 15.0f, 16.0f
    };
    float b[16];
    std::memcpy(b, a, sizeof(a));
    EXPECT_TRUE(fsr3::matrix_test::matricesEqual(a, b, 16));
}

TEST(MatrixEqualityTest, DifferentMatricesNotEqual) {
    float a[16] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f,
                   9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f};
    float b[16] = {0};
    EXPECT_FALSE(fsr3::matrix_test::matricesEqual(a, b, 16));
}

TEST(MatrixEqualityTest, NullIsNotEqual) {
    float a[16] = {0};
    EXPECT_FALSE(fsr3::matrix_test::matricesEqual(nullptr, a, 16));
    EXPECT_FALSE(fsr3::matrix_test::matricesEqual(a, nullptr, 16));
}

TEST(MatrixEqualityTest, WrongDimensionNotEqual) {
    float a[16] = {0};
    float b[16] = {0};
    EXPECT_FALSE(fsr3::matrix_test::matricesEqual(a, b, 9));
}

}  // namespace