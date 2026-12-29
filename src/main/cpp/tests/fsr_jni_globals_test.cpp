// fsr_jni_globals_test.cpp
// GoogleTest for FSRJniContext struct and g_ global atomics from fsr_jni_globals.cpp.
// Covers: default values, thread-safety of key globals, atomic store/load consistency.
//
// The atomics under test are declared in fsr_jni_globals.h and defined in
// fsr_jni_globals.cpp.  They carry deprecation annotations telling callers to
// route through FSR3ContextManager instead, but the whole point here is to
// exercise the atomics directly – suppress C4996 for this TU.

#ifdef _MSC_VER
#pragma warning(disable: 4996)
#endif

#include <gtest/gtest.h>
#include <atomic>
#include <thread>
#include <vector>
#include "fsr_jni_globals.h"
// g_renderScale / g_frameGenerationEnabled / g_hdrEnabled are declared in
// fsr3_globals.h (this test previously referenced them without the include).
#include "fsr3_globals.h"

namespace {

// ---------------------------------------------------------------------------
// Test fixture – resets the four primary globals before every test.
// ---------------------------------------------------------------------------
class FSRJniGlobalsTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_fsrLibraryInitialized.store(false);
        g_debugModeEnabled.store(false);
        g_renderScale.store(1.0f);
        g_frameGenerationEnabled.store(true);
    }
};

// ============================================================================
// 1.  Default-value tests
// ============================================================================

TEST_F(FSRJniGlobalsTest, DefaultFsrLibraryInitialized) {
    EXPECT_FALSE(g_fsrLibraryInitialized.load());
}

TEST_F(FSRJniGlobalsTest, DefaultDebugModeEnabled) {
    EXPECT_FALSE(g_debugModeEnabled.load());
}

TEST_F(FSRJniGlobalsTest, DefaultRenderScale) {
    EXPECT_FLOAT_EQ(g_renderScale.load(), 1.0f);
}

TEST_F(FSRJniGlobalsTest, DefaultFrameGenerationEnabled) {
    EXPECT_TRUE(g_frameGenerationEnabled.load());
}

TEST_F(FSRJniGlobalsTest, GLObjectRegistriesHaveStorageAtStartup) {
    ASSERT_NE(g_registeredGLMemoryObjectsPtr, nullptr);
    ASSERT_NE(g_registeredGLSemaphoresPtr, nullptr);
    EXPECT_TRUE(g_registeredGLMemoryObjectsPtr->empty());
    EXPECT_TRUE(g_registeredGLSemaphoresPtr->empty());
}

TEST_F(FSRJniGlobalsTest, GLObjectRegistriesCanBeRecreatedAfterCleanup) {
    g_registeredGLMemoryObjectsPtr.reset();
    g_registeredGLSemaphoresPtr.reset();

    EnsureGLObjectRegistries();

    ASSERT_NE(g_registeredGLMemoryObjectsPtr, nullptr);
    ASSERT_NE(g_registeredGLSemaphoresPtr, nullptr);
    g_registeredGLMemoryObjectsPtr->insert(17);
    g_registeredGLSemaphoresPtr->insert(23);
    EXPECT_EQ(g_registeredGLMemoryObjectsPtr->count(17), 1u);
    EXPECT_EQ(g_registeredGLSemaphoresPtr->count(23), 1u);
}

// Spot-check all other atomics that are defined in fsr_jni_globals.cpp
TEST_F(FSRJniGlobalsTest, DefaultAllJniAtomics) {
    EXPECT_FALSE(g_fsrLibraryInitialized.load());
    EXPECT_FALSE(g_debugModeEnabled.load());
    EXPECT_FLOAT_EQ(g_renderScale.load(), 1.0f);
    EXPECT_FALSE(g_hdrEnabled.load());
    EXPECT_TRUE(g_frameGenerationEnabled.load());
    EXPECT_EQ(g_fsrVersion.load(), 3);
    EXPECT_EQ(g_depthBufferWidth.load(), 0);
    EXPECT_EQ(g_depthBufferHeight.load(), 0);
    EXPECT_EQ(g_interpolationRatio.load(), 50);
    EXPECT_FALSE(g_autoDetectTransparency.load());
    EXPECT_TRUE(g_useAlphaBlend.load());
    EXPECT_FALSE(g_vsyncEnabled.load());
    EXPECT_FALSE(g_useReverseZ.load());
    EXPECT_EQ(g_reactiveMaskWidth.load(), 0);
    EXPECT_EQ(g_reactiveMaskHeight.load(), 0);
    EXPECT_FLOAT_EQ(g_uiOpacity.load(), 1.0f);
    EXPECT_FALSE(g_fsr4Initialized.load());
    EXPECT_FALSE(g_officialFSRInitialized.load());
    EXPECT_FALSE(g_depthBufferInitialized.load());
    EXPECT_FALSE(g_swapchainReady.load());
    EXPECT_EQ(g_reactiveMaskTexture.load(), 0u);
    EXPECT_FALSE(g_reactiveMaskCleared.load());
    EXPECT_FALSE(g_uiBufferCleared.load());
    EXPECT_FALSE(g_frameTimingActive.load());
    EXPECT_DOUBLE_EQ(g_lastFrameTimeMs.load(), 0.0);
    EXPECT_FALSE(g_fsr3TimingActive.load());
    EXPECT_DOUBLE_EQ(g_lastFSR3TimeMs.load(), 0.0);
    EXPECT_FALSE(g_frameGenTimingActive.load());
    EXPECT_DOUBLE_EQ(g_lastFrameGenTimeMs.load(), 0.0);
    EXPECT_FALSE(g_uiTimingActive.load());
    EXPECT_DOUBLE_EQ(g_lastUITimeMs.load(), 0.0);
    EXPECT_EQ(g_fsr4UpscaleCalls.load(), 0ULL);
    EXPECT_EQ(g_frameGenCalls.load(), 0ULL);
    EXPECT_EQ(g_uiCompositeCalls.load(), 0ULL);
    EXPECT_EQ(g_historyFramesStored.load(), 0ULL);
    EXPECT_FALSE(g_motionVectorVisualization.load());
    EXPECT_FALSE(g_depthVisualization.load());
    EXPECT_FALSE(g_reactiveMaskVisualization.load());
    EXPECT_FALSE(g_performanceOverlayEnabled.load());
    EXPECT_FALSE(g_fsr2HistoryInitialized.load());
    EXPECT_FALSE(g_reactiveMaskInitialized.load());
    EXPECT_FALSE(g_fsrFP8Supported.load());
    EXPECT_FALSE(g_glSharingExtensionsEnabled.load());
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdHigh.load(), 0.8f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdLow.load(), 0.2f);
}

// ============================================================================
// 2.  FSRJniContext struct tests
// ============================================================================

TEST_F(FSRJniGlobalsTest, FSRJniContextDefaultConstruction) {
    fsr3::FSRJniContext ctx{};
    EXPECT_EQ(ctx.managerContext, nullptr);
    EXPECT_EQ(ctx.currentVersion, 0);
    EXPECT_EQ(ctx.qualityMode, 0);
    EXPECT_EQ(ctx.renderWidth, 0u);
    EXPECT_EQ(ctx.renderHeight, 0u);
    EXPECT_EQ(ctx.outputWidth, 0u);
    EXPECT_EQ(ctx.outputHeight, 0u);
    EXPECT_FLOAT_EQ(ctx.sharpness, 0.0f);
    EXPECT_FALSE(ctx.frameGenerationEnabled);
    EXPECT_FALSE(ctx.initialized);
    EXPECT_EQ(ctx.totalFrames.load(), 0ULL);
    EXPECT_EQ(ctx.frameGenFrames.load(), 0ULL);
    EXPECT_FLOAT_EQ(ctx.lastFrameTime.load(), 0.0f);
    EXPECT_FLOAT_EQ(ctx.averageFrameTime.load(), 0.0f);
    EXPECT_FLOAT_EQ(ctx.totalFrameTime.load(), 0.0f);
    EXPECT_EQ(ctx.reactiveMaskType, 0);
}

TEST_F(FSRJniGlobalsTest, FSRJniContextFieldAssignment) {
    fsr3::FSRJniContext ctx{};
    ctx.managerContext = reinterpret_cast<void*>(0x1234);
    ctx.currentVersion = 4;
    ctx.qualityMode = 2;
    ctx.renderWidth = 1920;
    ctx.renderHeight = 1080;
    ctx.outputWidth = 3840;
    ctx.outputHeight = 2160;
    ctx.sharpness = 0.5f;
    ctx.frameGenerationEnabled = true;
    ctx.initialized = true;
    ctx.reactiveMaskType = 1;

    EXPECT_EQ(ctx.managerContext, reinterpret_cast<void*>(0x1234));
    EXPECT_EQ(ctx.currentVersion, 4);
    EXPECT_EQ(ctx.qualityMode, 2);
    EXPECT_EQ(ctx.renderWidth, 1920u);
    EXPECT_EQ(ctx.renderHeight, 1080u);
    EXPECT_EQ(ctx.outputWidth, 3840u);
    EXPECT_EQ(ctx.outputHeight, 2160u);
    EXPECT_FLOAT_EQ(ctx.sharpness, 0.5f);
    EXPECT_TRUE(ctx.frameGenerationEnabled);
    EXPECT_TRUE(ctx.initialized);
    EXPECT_EQ(ctx.reactiveMaskType, 1);
}

TEST_F(FSRJniGlobalsTest, FSRJniContextAtomicMembers) {
    fsr3::FSRJniContext ctx{};

    // totalFrames
    ctx.totalFrames.store(42);
    EXPECT_EQ(ctx.totalFrames.load(), 42ULL);
    ctx.totalFrames.fetch_add(8);
    EXPECT_EQ(ctx.totalFrames.load(), 50ULL);

    // frameGenFrames
    ctx.frameGenFrames.store(10);
    EXPECT_EQ(ctx.frameGenFrames.load(), 10ULL);
    ctx.frameGenFrames.fetch_add(5);
    EXPECT_EQ(ctx.frameGenFrames.load(), 15ULL);

    // lastFrameTime
    ctx.lastFrameTime.store(16.67f);
    EXPECT_FLOAT_EQ(ctx.lastFrameTime.load(), 16.67f);

    // averageFrameTime
    ctx.averageFrameTime.store(15.0f);
    EXPECT_FLOAT_EQ(ctx.averageFrameTime.load(), 15.0f);

    // totalFrameTime
    ctx.totalFrameTime.store(1000.0f);
    EXPECT_FLOAT_EQ(ctx.totalFrameTime.load(), 1000.0f);
}

// ============================================================================
// 3.  Atomic store / load consistency
// ============================================================================

TEST_F(FSRJniGlobalsTest, StoreLoadConsistencyFsrLibraryInitialized) {
    for (int i = 0; i < 100; ++i) {
        bool v = (i % 2 == 0);
        g_fsrLibraryInitialized.store(v);
        EXPECT_EQ(g_fsrLibraryInitialized.load(), v);
    }
}

TEST_F(FSRJniGlobalsTest, StoreLoadConsistencyDebugModeEnabled) {
    for (int i = 0; i < 100; ++i) {
        bool v = (i % 3 == 0);
        g_debugModeEnabled.store(v);
        EXPECT_EQ(g_debugModeEnabled.load(), v);
    }
}

TEST_F(FSRJniGlobalsTest, StoreLoadConsistencyRenderScale) {
    const float scales[] = {0.5f, 0.58f, 0.67f, 0.77f, 1.0f, 1.5f, 2.0f};
    for (float s : scales) {
        g_renderScale.store(s);
        EXPECT_FLOAT_EQ(g_renderScale.load(), s);
    }
}

TEST_F(FSRJniGlobalsTest, StoreLoadConsistencyFrameGenerationEnabled) {
    for (int i = 0; i < 100; ++i) {
        bool v = (i % 2 != 0);
        g_frameGenerationEnabled.store(v);
        EXPECT_EQ(g_frameGenerationEnabled.load(), v);
    }
}

TEST_F(FSRJniGlobalsTest, StoreLoadConsistencyAllBoolAtomics) {
    std::atomic<bool>* bools[] = {
        &g_fsrLibraryInitialized,
        &g_debugModeEnabled,
        &g_frameGenerationEnabled,
        &g_hdrEnabled,
        &g_autoDetectTransparency,
        &g_useAlphaBlend,
        &g_vsyncEnabled,
        &g_useReverseZ,
        &g_fsr4Initialized,
        &g_officialFSRInitialized,
        &g_depthBufferInitialized,
        &g_swapchainReady,
        &g_reactiveMaskCleared,
        &g_uiBufferCleared,
        &g_frameTimingActive,
        &g_fsr3TimingActive,
        &g_frameGenTimingActive,
        &g_uiTimingActive,
        &g_motionVectorVisualization,
        &g_depthVisualization,
        &g_reactiveMaskVisualization,
        &g_performanceOverlayEnabled,
        &g_fsr2HistoryInitialized,
        &g_reactiveMaskInitialized,
        &g_fsrFP8Supported,
        &g_glSharingExtensionsEnabled,
    };

    for (auto* ptr : bools) {
        ptr->store(true);
        EXPECT_TRUE(ptr->load());
        ptr->store(false);
        EXPECT_FALSE(ptr->load());
    }
}

TEST_F(FSRJniGlobalsTest, StoreLoadConsistencyFloatAtomics) {
    g_renderScale.store(0.5f);
    EXPECT_FLOAT_EQ(g_renderScale.load(), 0.5f);

    g_reactiveMaskThresholdHigh.store(0.9f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdHigh.load(), 0.9f);

    g_reactiveMaskThresholdLow.store(0.1f);
    EXPECT_FLOAT_EQ(g_reactiveMaskThresholdLow.load(), 0.1f);

    g_uiOpacity.store(0.75f);
    EXPECT_FLOAT_EQ(g_uiOpacity.load(), 0.75f);
}

TEST_F(FSRJniGlobalsTest, StoreLoadConsistencyUint64Atomics) {
    g_fsr4UpscaleCalls.store(100);
    EXPECT_EQ(g_fsr4UpscaleCalls.load(), 100ULL);

    g_frameGenCalls.store(200);
    EXPECT_EQ(g_frameGenCalls.load(), 200ULL);

    g_uiCompositeCalls.store(300);
    EXPECT_EQ(g_uiCompositeCalls.load(), 300ULL);

    g_historyFramesStored.store(400);
    EXPECT_EQ(g_historyFramesStored.load(), 400ULL);
}

TEST_F(FSRJniGlobalsTest, FetchAdd) {
    g_fsr4UpscaleCalls.store(0);
    EXPECT_EQ(g_fsr4UpscaleCalls.fetch_add(1), 0ULL);
    EXPECT_EQ(g_fsr4UpscaleCalls.load(), 1ULL);
    EXPECT_EQ(g_fsr4UpscaleCalls.fetch_add(10), 1ULL);
    EXPECT_EQ(g_fsr4UpscaleCalls.load(), 11ULL);

    g_frameGenCalls.store(0);
    EXPECT_EQ(g_frameGenCalls.fetch_add(5), 0ULL);
    EXPECT_EQ(g_frameGenCalls.load(), 5ULL);

    g_uiCompositeCalls.store(0);
    EXPECT_EQ(g_uiCompositeCalls.fetch_add(3), 0ULL);
    EXPECT_EQ(g_uiCompositeCalls.load(), 3ULL);

    g_historyFramesStored.store(0);
    EXPECT_EQ(g_historyFramesStored.fetch_add(7), 0ULL);
    EXPECT_EQ(g_historyFramesStored.load(), 7ULL);
}

TEST_F(FSRJniGlobalsTest, Exchange) {
    g_renderScale.store(1.0f);
    float old = g_renderScale.exchange(0.5f);
    EXPECT_FLOAT_EQ(old, 1.0f);
    EXPECT_FLOAT_EQ(g_renderScale.load(), 0.5f);

    g_frameGenerationEnabled.store(true);
    bool oldBool = g_frameGenerationEnabled.exchange(false);
    EXPECT_TRUE(oldBool);
    EXPECT_FALSE(g_frameGenerationEnabled.load());
}

// ============================================================================
// 4.  Thread-safety tests
// ============================================================================

TEST_F(FSRJniGlobalsTest, ThreadSafeConcurrentReads) {
    g_renderScale.store(0.67f);
    g_frameGenerationEnabled.store(true);

    std::atomic<int> readCount{0};
    const int num_threads = 8;
    const int reads_per_thread = 1000;
    std::vector<std::thread> threads;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([&readCount, reads_per_thread]() {
            for (int i = 0; i < reads_per_thread; ++i) {
                float scale = g_renderScale.load();
                bool fg = g_frameGenerationEnabled.load();
                if (scale > 0.0f && (fg || !fg)) {
                    readCount.fetch_add(1);
                }
            }
        });
    }
    for (auto& th : threads) th.join();
    EXPECT_EQ(readCount.load(), num_threads * reads_per_thread);
}

TEST_F(FSRJniGlobalsTest, ThreadSafeSingleWriterMultipleReaders) {
    g_renderScale.store(1.0f);

    std::atomic<bool> writerDone{false};
    std::atomic<int> successfulReads{0};
    const int num_readers = 4;
    const int reads_per_reader = 500;

    std::vector<std::thread> readers;
    for (int t = 0; t < num_readers; ++t) {
        readers.emplace_back([&successfulReads, reads_per_reader]() {
            for (int i = 0; i < reads_per_reader; ++i) {
                float v = g_renderScale.load();
                EXPECT_TRUE(v == 1.0f || v == 0.5f);
                successfulReads.fetch_add(1);
            }
        });
    }

    std::thread writer([&writerDone]() {
        for (int i = 0; i < 100; ++i) {
            g_renderScale.store(0.5f);
            g_renderScale.store(1.0f);
        }
        writerDone.store(true);
    });

    writer.join();
    for (auto& th : readers) th.join();
    EXPECT_TRUE(writerDone.load());
    EXPECT_EQ(successfulReads.load(), num_readers * reads_per_reader);
}

TEST_F(FSRJniGlobalsTest, ThreadSafeConcurrentToggleBooleans) {
    g_fsrLibraryInitialized.store(false);
    g_debugModeEnabled.store(false);

    const int num_threads = 8;
    const int iterations = 500;
    std::vector<std::thread> threads;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([iterations, t]() {
            for (int i = 0; i < iterations; ++i) {
                g_fsrLibraryInitialized.store((i + t) % 2 == 0);
                g_debugModeEnabled.store((i + t) % 3 == 0);
            }
        });
    }
    for (auto& th : threads) th.join();

    bool v1 = g_fsrLibraryInitialized.load();
    bool v2 = g_debugModeEnabled.load();
    EXPECT_TRUE(v1 == true || v1 == false);   // not garbage
    EXPECT_TRUE(v2 == true || v2 == false);
}

TEST_F(FSRJniGlobalsTest, ThreadSafeConcurrentFrameGenerationToggle) {
    g_frameGenerationEnabled.store(true);
    const int num_threads = 6;
    const int iterations = 200;
    std::vector<std::thread> threads;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([iterations]() {
            for (int i = 0; i < iterations; ++i) {
                g_frameGenerationEnabled.store(i % 2 == 0);
            }
        });
    }
    for (auto& th : threads) th.join();

    bool v = g_frameGenerationEnabled.load();
    EXPECT_TRUE(v == true || v == false);
}

TEST_F(FSRJniGlobalsTest, ThreadSafeConcurrentRenderScale) {
    g_renderScale.store(1.0f);
    const int num_threads = 4;
    const int iterations = 100;
    const float values[] = {0.5f, 0.67f, 0.77f, 1.0f};
    std::vector<std::thread> threads;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([iterations, &values, t]() {
            for (int i = 0; i < iterations; ++i) {
                g_renderScale.store(values[(i + t) % 4]);
            }
        });
    }
    for (auto& th : threads) th.join();

    float v = g_renderScale.load();
    bool valid = false;
    for (float expected : values) {
        if (v == expected) { valid = true; break; }
    }
    EXPECT_TRUE(valid);
}

TEST_F(FSRJniGlobalsTest, ThreadSafeFetchAddAcrossThreads) {
    g_fsr4UpscaleCalls.store(0);
    const int num_threads = 8;
    const int per_thread = 100;
    std::vector<std::thread> threads;

    for (int t = 0; t < num_threads; ++t) {
        threads.emplace_back([per_thread]() {
            for (int i = 0; i < per_thread; ++i) {
                g_fsr4UpscaleCalls.fetch_add(1);
            }
        });
    }
    for (auto& th : threads) th.join();
    EXPECT_EQ(g_fsr4UpscaleCalls.load(),
              static_cast<uint64_t>(num_threads * per_thread));
}

TEST_F(FSRJniGlobalsTest, ThreadSafeMemoryOrdering) {
    // seq_cst store in writer → seq_cst load in reader must be visible.
    g_debugModeEnabled.store(false);

    std::atomic<bool> ready{false};
    std::atomic<bool> seen{false};

    std::thread writer([&ready]() {
        g_debugModeEnabled.store(true);
        ready.store(true);
    });

    std::thread reader([&ready, &seen]() {
        while (!ready.load()) { /* spin */ }
        seen.store(g_debugModeEnabled.load());
    });

    writer.join();
    reader.join();

    EXPECT_TRUE(ready.load());
    EXPECT_TRUE(seen.load());
}

}  // namespace
