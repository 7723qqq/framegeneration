#include "fsr3_profiler.h"
#include "fsr_log.h"
#include <chrono>
#include <cstdio>
#include <cstring>

namespace {

struct ProfilerState {
    bool enabled = false;
    bool initialized = false;
    std::chrono::high_resolution_clock::time_point frameStart;
    std::chrono::high_resolution_clock::time_point lastFrameEnd;
    float lastFrameTimeMs = 0.0f;
    float avgFrameTimeMs = 0.0f;
    uint64_t totalFrames = 0;
    float minFrameTimeMs = 1e9f;
    float maxFrameTimeMs = 0.0f;
};

static ProfilerState s_profiler;

} // anonymous namespace

void Fsr3ProfilerInit(void) {
    if (s_profiler.initialized) return;
    s_profiler = {};
    s_profiler.initialized = true;
    s_profiler.enabled = true;
    s_profiler.lastFrameEnd = std::chrono::high_resolution_clock::now();
    FSR_LOG_INFO("FSR3 profiler initialized");
}

void Fsr3ProfilerBeginFrame(void) {
    if (!s_profiler.initialized || !s_profiler.enabled) return;
    s_profiler.frameStart = std::chrono::high_resolution_clock::now();
}

void Fsr3ProfilerEndFrame(void) {
    if (!s_profiler.initialized || !s_profiler.enabled) return;

    auto now = std::chrono::high_resolution_clock::now();
    float frameTime = std::chrono::duration<float, std::milli>(now - s_profiler.frameStart).count();

    s_profiler.lastFrameTimeMs = frameTime;
    s_profiler.totalFrames++;

    if (s_profiler.totalFrames == 1) {
        s_profiler.avgFrameTimeMs = frameTime;
    } else {
        s_profiler.avgFrameTimeMs = s_profiler.avgFrameTimeMs * 0.95f + frameTime * 0.05f;
    }

    if (frameTime < s_profiler.minFrameTimeMs) s_profiler.minFrameTimeMs = frameTime;
    if (frameTime > s_profiler.maxFrameTimeMs) s_profiler.maxFrameTimeMs = frameTime;

    s_profiler.lastFrameEnd = now;
}

void Fsr3ProfilerShutdown(void) {
    if (!s_profiler.initialized) return;

    FSR_LOG_INFO("FSR3 profiler shutdown: total=%llu avg=%.2fms min=%.2fms max=%.2fms",
                 static_cast<unsigned long long>(s_profiler.totalFrames),
                 s_profiler.avgFrameTimeMs, s_profiler.minFrameTimeMs, s_profiler.maxFrameTimeMs);

    s_profiler = {};
}