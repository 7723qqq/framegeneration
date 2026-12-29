#pragma once

#include <cstdint>

namespace fsr3 {
namespace jni {

inline bool HasRequiredArrayLength(int32_t actualLength, int32_t requiredLength) {
    return requiredLength >= 0 && actualLength >= requiredLength;
}

} // namespace jni
} // namespace fsr3
