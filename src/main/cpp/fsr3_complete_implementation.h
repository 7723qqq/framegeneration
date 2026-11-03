#ifndef FSR3_COMPLETE_IMPLEMENTATION_H
#define FSR3_COMPLETE_IMPLEMENTATION_H

#include "fsr3_native_interface.h"
#include "fsr3_context.h"
#include <memory>
#include <mutex>

namespace fsr3 {

class CompleteImplementation {
public:

    static CompleteImplementation& getInstance();

    bool initialize();

    void shutdown();

    FSR3Context* createContext(const FSR3InitParams* params);

    void destroyContext(FSR3Context* context);

    FSR3Result dispatch(FSR3Context* context, const FSR3DispatchParams* params);

    FSR3Result dispatchFrameGeneration(FSR3Context* context, const FSR3FrameGenParams* params);

    FSR3Result dispatchOpticalFlow(FSR3Context* context, const FSR3OpticalFlowParams* params);

    void getJitterOffset(FSR3Context* context, int frameId, float& jitterX, float& jitterY);

    FSR3Result setSharpness(FSR3Context* context, float sharpness);

    FSR3Result setQualityMode(FSR3Context* context, FSR3QualityMode mode);

    FSR3Result setDepthConfig(FSR3Context* context, int inverted, int infinite, float near, float far);

    FSR3Result resetHistory(FSR3Context* context);

    void getStats(FSR3Context* context, FSR3Stats* stats);

    bool isFrameGenerationSupported() const;

    bool isFSR4Supported() const;

    bool isMLSupported() const;

    const char* getVersion() const;

    uint32_t getVersionCode() const;

    bool isInitialized() const { return initialized_; }

private:
    CompleteImplementation() = default;
    ~CompleteImplementation();
    bool initialized_ = false;
    std::mutex mutex_;
};

}

#endif
