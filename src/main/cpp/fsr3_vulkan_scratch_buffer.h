#ifndef FSR3_VULKAN_SCRATCH_BUFFER_H
#define FSR3_VULKAN_SCRATCH_BUFFER_H

#include <cstdint>
#include <cstdlib>

namespace FSR3Vulkan {

struct ScratchBuffer {
    void* data_ = nullptr;
    size_t size_ = 0;

    bool allocate(size_t size) {
        if (data_ && size_ == size) return true;
        reset();
        data_ = malloc(size);
        if (!data_) return false;
        size_ = size;
        return true;
    }

    void* getData() const { return data_; }
    size_t getSize() const { return size_; }

    void reset() {
        if (data_) free(data_);
        data_ = nullptr;
        size_ = 0;
    }
};

}

#endif