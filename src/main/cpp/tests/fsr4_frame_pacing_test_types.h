// fsr4_frame_pacing_test_types.h
// Shared type definitions for the frame pacing unit tests.
//
// These types were previously duplicated (with DIFFERENT definitions) in both
// fsr4_frame_pacing_test.cpp (member-less JitterCalculator stub) and
// fsr4_frame_pacing_test_impl.cpp (full member layout). Linking both
// translation units together violated the One Definition Rule: the test TU
// allocated objects using the stub layout while member functions from the
// impl TU accessed members at offsets where no storage existed, corrupting
// the stack/heap and crashing the suite. Keep the definitions HERE only.

#ifndef FSR4_FRAME_PACING_TEST_TYPES_H
#define FSR4_FRAME_PACING_TEST_TYPES_H

#include <cstdint>
#include <cstddef>
#include <deque>

namespace fsr4 {
namespace frame_pacing_test {

struct FramePacingConstants {
    static constexpr size_t MIN_HISTORY_SIZE = 30;
    static constexpr float MAX_FRAME_TIME_MULTIPLIER = 3.0f;
    static constexpr float P95_WEIGHT = 1.2f;
    static constexpr float JITTER_WEIGHT = 0.5f;
    static constexpr float BASE_MARGIN_MS = 0.5f;
    static constexpr size_t FPS_WINDOW_FRAMES = 120;
    static constexpr size_t MAX_JITTER_HISTORY = 60;
};

struct FrameTimingData {
    uint64_t renderTimeNs = 0;
    uint64_t fsrInferenceNs = 0;
    uint64_t presentTimeNs = 0;
    uint64_t totalFrameTimeNs = 0;
    uint64_t timestamp = 0;
};

struct FramePacingStats {
    float averageFps = 0.0f;
    float minFps = 0.0f;
    float maxFps = 0.0f;
    float fpsVariance = 0.0f;
    float averageFrameTimeMs = 0.0f;
    uint64_t averageRenderTimeNs = 0;
    uint64_t averageFSRTimeNs = 0;
    uint64_t averagePresentTimeNs = 0;
    uint64_t p95FrameTimeNs = 0;
    uint64_t p99FrameTimeNs = 0;
};

// JitterCalculator class (full definition; methods implemented in
// fsr4_frame_pacing_test_impl.cpp)
class JitterCalculator {
public:
    JitterCalculator();

    void recordFrameTime(uint64_t frameTimeNs);
    uint64_t getJitter() const;
    uint64_t getAverageFrameTime() const;
    void reset();

private:
    std::deque<uint64_t> frameTimes_;
    uint64_t lastFrameTime_ = 0;
    uint64_t sumFrameTimes_ = 0;
    bool firstFrame_ = true;

    // Running variance tracking (Welford's online algorithm)
    // Maintains sum of squared differences from the current mean
    double m2_ = 0.0;
    uint64_t count_ = 0;
    double mean_ = 0.0;

    void updateWelford(uint64_t value);
};

}  // namespace frame_pacing_test
}  // namespace fsr4

#endif  // FSR4_FRAME_PACING_TEST_TYPES_H
