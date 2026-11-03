#ifndef FSR3_MOTION_VECTOR_GENERATOR_IMPL_H
#define FSR3_MOTION_VECTOR_GENERATOR_IMPL_H

#include "fsr3_motion_vector_generator.h"

namespace framegen {
namespace fsr3 {

class MotionVectorGeneratorImpl : public MotionVectorGenerator {
public:

    void UploadToGPU(const void* data, size_t size);

    bool GenerateMotionVectorsGPU(
        VkCommandBuffer commandBuffer,
        const float* modelMatrix,
        const float* previousModelMatrix
    );

    bool GenerateMotionVectorsCPUFallback(
        VkCommandBuffer commandBuffer,
        const float* modelMatrix,
        const float* previousModelMatrix
    );

    void SetPreviousJitterOffset(float jitterX, float jitterY) {
        prevJitterX_ = jitterX;
        prevJitterY_ = jitterY;
    }

    void GetCurrentMatrices(float* view, float* proj) const {
        if (view) memcpy(view, currentViewMatrix_, sizeof(float) * 16);
        if (proj) memcpy(proj, currentProjectionMatrix_, sizeof(float) * 16);
    }

    void GetPreviousMatrices(float* view, float* proj) const {
        if (view) memcpy(view, previousViewMatrix_, sizeof(float) * 16);
        if (proj) memcpy(proj, previousProjectionMatrix_, sizeof(float) * 16);
    }

protected:
    float prevJitterX_ = 0.0f;
    float prevJitterY_ = 0.0f;
};

}
}

#endif
