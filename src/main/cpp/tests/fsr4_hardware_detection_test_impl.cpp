// fsr4_hardware_detection_test_impl.cpp
// Lightweight standalone reimplementation of GPU vendor detection, FSR4 capability
// flag checks, and device name parsing functions for unit testing.
// Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production code in:
//   - fsr_hardware_detector.cpp (framegen::hardware namespace)
//   - fsr4/fsr4_hardware_detection.cpp (fsr4::vulkan namespace)

#include <cstdint>
#include <cstring>
#include <string>
#include <sstream>
#include <vector>

// Standalone Vulkan API version macros (no vulkan.h dependency)
#define VK_API_VERSION_1_0 ((1u << 22) | (0u << 12) | (0u))
#define VK_API_VERSION_1_1 ((1u << 22) | (1u << 12) | (0u))
#define VK_API_VERSION_1_2 ((1u << 22) | (2u << 12) | (0u))
#define VK_API_VERSION_1_3 ((1u << 22) | (3u << 12) | (0u))
#define VK_VERSION_MAJOR(v) ((uint32_t)(v) >> 22)
#define VK_VERSION_MINOR(v) (((uint32_t)(v) >> 12) & 0x3FFU)
#define VK_VERSION_PATCH(v) ((uint32_t)(v) & 0xFFFU)

// ============================================================================
// Namespace: framegen::hardware (mirrors fsr_hardware_detector.h)
// ============================================================================
namespace framegen {
namespace hardware {

enum class GPUVendor : uint32_t {
    Unknown = 0,
    AMD = 1,
    NVIDIA = 2,
    Intel = 3,
    Apple = 4,
    ARM = 5,
    Qualcomm = 6
};

enum class FSRVersion : uint32_t {
    FSR1 = 1,
    FSR2 = 2,
    FSR3 = 3,
    FSR4 = 4
};

struct GPUCapabilities {
    bool supportsVulkan12 = false;
    bool supportsVulkan13 = false;
    bool supportsDescriptorIndexing = false;
    bool supportsScalarBlockLayout = false;
    bool supportsTimelineSemaphores = false;
    bool supportsSynchronization2 = false;
    bool supportsDynamicRendering = false;
    bool supportsFP16 = false;
    bool supportsFP8 = false;
    bool supportsINT8 = false;
    bool supportsTensorCores = false;
    bool supportsMatrixCores = false;
    bool supportsMeshShaders = false;
    bool supportsRayTracing = false;
    bool supportsVariableRateShading = false;
    bool supportsFragmentShadingRate = false;
    bool supportsExternalMemory = false;
    bool supportsExternalSemaphore = false;
    uint32_t maxTextureSize = 0;
    uint32_t maxComputeWorkGroupSize = 0;
    uint64_t maxMemoryAllocationSize = 0;
    uint32_t memoryTypeBits = 0;
    float maxSamplerAnisotropy = 0.0f;
};

struct GPUInfo {
    GPUVendor vendor = GPUVendor::Unknown;
    std::string name;
    std::string driverVersion;
    std::string apiVersion;
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    uint32_t driverVersionNum = 0;
    GPUCapabilities capabilities;
    bool isDiscrete = false;
    bool isIntegrated = false;
    bool isVirtual = false;
    uint64_t dedicatedVideoMemory = 0;
    uint64_t dedicatedSystemMemory = 0;
    uint64_t sharedSystemMemory = 0;
    uint32_t computeUnits = 0;
    uint32_t maxClockFrequency = 0;
    bool recommendedFSR4 = false;
    bool recommendedFSR3 = false;
    bool recommendedFSR2 = false;
    bool recommendedFSR1 = false;
    FSRVersion recommendedVersion = FSRVersion::FSR2;
    FSRVersion maxSupportedVersion = FSRVersion::FSR2;
};

// -----------------------------------------------------------------------
// Vendor ID constants (from fsr_hardware_detector.h inline + fsr4/fsr4_hardware_detection.cpp)
// -----------------------------------------------------------------------
static constexpr uint32_t VENDOR_ID_AMD = 0x1002;
static constexpr uint32_t VENDOR_ID_NVIDIA = 0x10DE;
static constexpr uint32_t VENDOR_ID_INTEL = 0x8086;
static constexpr uint32_t VENDOR_ID_APPLE = 0x106B;
static constexpr uint32_t VENDOR_ID_ARM = 0x13B5;
static constexpr uint32_t VENDOR_ID_QUALCOMM = 0x5143;

// -----------------------------------------------------------------------
// VRAM minimums (from fsr_hardware_detector.cpp)
// -----------------------------------------------------------------------
static constexpr uint64_t VRAM_FSR4_MINIMUM = 8ULL * 1024 * 1024 * 1024;
static constexpr uint64_t VRAM_FSR3_MINIMUM = 6ULL * 1024 * 1024 * 1024;
static constexpr uint64_t VRAM_FSR2_MINIMUM = 4ULL * 1024 * 1024 * 1024;
static constexpr uint64_t VRAM_FSR1_MINIMUM = 2ULL * 1024 * 1024 * 1024;

// -----------------------------------------------------------------------
// AMD Device ID tables (from fsr_hardware_detector.cpp)
// -----------------------------------------------------------------------
template<size_t N>
static bool IsDeviceIdInList(uint32_t deviceId, const uint32_t (&list)[N]) {
    for (size_t i = 0; i < N; i++) {
        if (list[i] == deviceId) {
            return true;
        }
    }
    return false;
}

static const uint32_t RDNA4_DEVICE_IDS[] = {
    0x9400, 0x9401, 0x9402, 0x9403,
    0x9404, 0x9405, 0x9406, 0x9407,
    0x9408, 0x9409, 0x940A, 0x940B,
    0x940C, 0x940D, 0x940E, 0x940F,
    0x9410, 0x9411, 0x9412, 0x9413,
    0x9414, 0x9415, 0x9416, 0x9417,
    0x9418, 0x9419, 0x941A, 0x941B,
    0x941C, 0x941D, 0x941E, 0x941F,
    0x9420, 0x9421, 0x9422, 0x9423,
    0x9424, 0x9425, 0x9426, 0x9427,
    0x9428, 0x9429, 0x942A, 0x942B,
    0x942C, 0x942D, 0x942E, 0x942F,
    0x9430, 0x9431, 0x9432, 0x9433,
    0x9434, 0x9435, 0x9436, 0x9437,
    0x9438, 0x9439, 0x943A, 0x943B,
    0x943C, 0x943D, 0x943E, 0x943F,
    0x9440, 0x9441, 0x9442, 0x9443,
    0x9444, 0x9445, 0x9446, 0x9447,
    0x9448, 0x9449, 0x944A, 0x944B,
    0x944C, 0x944D, 0x944E, 0x944F,
    0x9450, 0x9451, 0x9452, 0x9453,
    0x9454, 0x9455, 0x9456, 0x9457,
    0x9458, 0x9459, 0x945A, 0x945B,
    0x945C, 0x945D, 0x945E, 0x945F,
    0x9460, 0x9461, 0x9462, 0x9463,
    0x9464, 0x9465, 0x9466, 0x9467,
    0x9468, 0x9469, 0x946A, 0x946B,
    0x946C, 0x946D, 0x946E, 0x946F,
    0x9470, 0x9471, 0x9472, 0x9473,
    0x9474, 0x9475, 0x9476, 0x9477,
    0x9478, 0x9479, 0x947A, 0x947B,
    0x947C, 0x947D, 0x947E, 0x947F,
    0x9480, 0x9481, 0x9482, 0x9483,
    0x9484, 0x9485, 0x9486, 0x9487,
    0x9488, 0x9489, 0x948A, 0x948B,
    0x948C, 0x948D, 0x948E, 0x948F,
    0x9490, 0x9491, 0x9492, 0x9493,
    0x9494, 0x9495, 0x9496, 0x9497,
    0x9498, 0x9499, 0x949A, 0x949B,
    0x949C, 0x949D, 0x949E, 0x949F,
    0x94A0, 0x94A1, 0x94A2, 0x94A3,
    0x94A4, 0x94A5, 0x94A6, 0x94A7,
    0x94A8, 0x94A9, 0x94AA, 0x94AB,
    0x94AC, 0x94AD, 0x94AE, 0x94AF,
    0x94B0, 0x94B1, 0x94B2, 0x94B3,
    0x94B4, 0x94B5, 0x94B6, 0x94B7,
    0x94B8, 0x94B9, 0x94BA, 0x94BB,
    0x94BC, 0x94BD, 0x94BE, 0x94BF,
    0x94C0, 0x94C1, 0x94C2, 0x94C3,
    0x94C4, 0x94C5, 0x94C6, 0x94C7,
    0x94C8, 0x94C9, 0x94CA, 0x94CB,
    0x94CC, 0x94CD, 0x94CE, 0x94CF,
    0x94D0, 0x94D1, 0x94D2, 0x94D3,
    0x94D4, 0x94D5, 0x94D6, 0x94D7,
    0x94D8, 0x94D9, 0x94DA, 0x94DB,
    0x94DC, 0x94DD, 0x94DE, 0x94DF,
    0x94E0, 0x94E1, 0x94E2, 0x94E3,
    0x94E4, 0x94E5, 0x94E6, 0x94E7,
    0x94E8, 0x94E9, 0x94EA, 0x94EB,
    0x94EC, 0x94ED, 0x94EE, 0x94EF,
    0x94F0, 0x94F1, 0x94F2, 0x94F3,
    0x94F4, 0x94F5, 0x94F6, 0x94F7,
    0x94F8, 0x94F9, 0x94FA, 0x94FB,
    0x94FC, 0x94FD, 0x94FE, 0x94FF,
    0x9500, 0x9501, 0x9502, 0x9503,
    0x9504, 0x9505, 0x9506, 0x9507,
    0x9508, 0x9509, 0x950A, 0x950B,
    0x950C, 0x950D, 0x950E, 0x950F,
    0x9510, 0x9511, 0x9512, 0x9513,
    0x9514, 0x9515, 0x9516, 0x9517,
    0x9518, 0x9519, 0x951A, 0x951B,
    0x951C, 0x951D, 0x951E, 0x951F,
    0x9520, 0x9521, 0x9522, 0x9523,
    0x9524, 0x9525, 0x9526, 0x9527,
    0x9528, 0x9529, 0x952A, 0x952B,
    0x952C, 0x952D, 0x952E, 0x952F,
    0x9530, 0x9531, 0x9532, 0x9533,
    0x9534, 0x9535, 0x9536, 0x9537,
    0x9538, 0x9539, 0x953A, 0x953B,
    0x953C, 0x953D, 0x953E, 0x953F,
    0x9540, 0x9541, 0x9542, 0x9543,
    0x9544, 0x9545, 0x9546, 0x9547,
    0x9548, 0x9549, 0x954A, 0x954B,
    0x954C, 0x954D, 0x954E, 0x954F,
    0x9550, 0x9551, 0x9552, 0x9553,
    0x9554, 0x9555, 0x9556, 0x9557,
    0x9558, 0x9559, 0x955A, 0x955B,
    0x955C, 0x955D, 0x955E, 0x955F,
    0x9560, 0x9561, 0x9562, 0x9563,
    0x9564, 0x9565, 0x9566, 0x9567,
    0x9568, 0x9569, 0x956A, 0x956B,
    0x956C, 0x956D, 0x956E, 0x956F,
    0x9570, 0x9571, 0x9572, 0x9573,
    0x9574, 0x9575, 0x9576, 0x9577,
    0x9578, 0x9579, 0x957A, 0x957B,
    0x957C, 0x957D, 0x957E, 0x957F,
    0x9580, 0x9581, 0x9582, 0x9583,
    0x9584, 0x9585, 0x9586, 0x9587,
    0x9588, 0x9589, 0x958A, 0x958B,
    0x958C, 0x958D, 0x958E, 0x958F,
    0x9590, 0x9591, 0x9592, 0x9593,
    0x9594, 0x9595, 0x9596, 0x9597,
    0x9598, 0x9599, 0x959A, 0x959B,
    0x959C, 0x959D, 0x959E, 0x959F,
    0x95A0, 0x95A1, 0x95A2, 0x95A3,
    0x95A4, 0x95A5, 0x95A6, 0x95A7,
    0x95A8, 0x95A9, 0x95AA, 0x95AB,
    0x95AC, 0x95AD, 0x95AE, 0x95AF,
    0x95B0, 0x95B1, 0x95B2, 0x95B3,
    0x95B4, 0x95B5, 0x95B6, 0x95B7,
    0x95B8, 0x95B9, 0x95BA, 0x95BB,
    0x95BC, 0x95BD, 0x95BE, 0x95BF,
    0x95C0, 0x95C1, 0x95C2, 0x95C3,
    0x95C4, 0x95C5, 0x95C6, 0x95C7,
    0x95C8, 0x95C9, 0x95CA, 0x95CB,
    0x95CC, 0x95CD, 0x95CE, 0x95CF,
    0x95D0, 0x95D1, 0x95D2, 0x95D3,
    0x95D4, 0x95D5, 0x95D6, 0x95D7,
    0x95D8, 0x95D9, 0x95DA, 0x95DB,
    0x95DC, 0x95DD, 0x95DE, 0x95DF,
    0x95E0, 0x95E1, 0x95E2, 0x95E3,
    0x95E4, 0x95E5, 0x95E6, 0x95E7,
    0x95E8, 0x95E9, 0x95EA, 0x95EB,
    0x95EC, 0x95ED, 0x95EE, 0x95EF,
    0x95F0, 0x95F1, 0x95F2, 0x95F3,
    0x95F4, 0x95F5, 0x95F6, 0x95F7,
    0x95F8, 0x95F9, 0x95FA, 0x95FB,
    0x95FC, 0x95FD, 0x95FE, 0x95FF,
    0x9600, 0x9601, 0x9602, 0x9603,
    0x9604, 0x9605, 0x9606, 0x9607,
    0x9608, 0x9609, 0x960A, 0x960B,
    0x960C, 0x960D, 0x960E, 0x960F,
    0x9610, 0x9611, 0x9612, 0x9613,
    0x9614, 0x9615, 0x9616, 0x9617,
    0x9618, 0x9619, 0x961A, 0x961B,
    0x961C, 0x961D, 0x961E, 0x961F,
    0x9620, 0x9621, 0x9622, 0x9623,
    0x9624, 0x9625, 0x9626, 0x9627,
    0x9628, 0x9629, 0x962A, 0x962B,
    0x962C, 0x962D, 0x962E, 0x962F,
    0x9630, 0x9631, 0x9632, 0x9633,
    0x9634, 0x9635, 0x9636, 0x9637,
    0x9638, 0x9639, 0x963A, 0x963B,
    0x963C, 0x963D, 0x963E, 0x963F,
    0x9640, 0x9641, 0x9642, 0x9643,
    0x9644, 0x9645, 0x9646, 0x9647,
    0x9648, 0x9649, 0x964A, 0x964B,
    0x964C, 0x964D, 0x964E, 0x964F,
    0x9650, 0x9651, 0x9652, 0x9653,
    0x9654, 0x9655, 0x9656, 0x9657,
    0x9658, 0x9659, 0x965A, 0x965B,
    0x965C, 0x965D, 0x965E, 0x965F,
    0x9660, 0x9661, 0x9662, 0x9663,
    0x9664, 0x9665, 0x9666, 0x9667,
    0x9668, 0x9669, 0x966A, 0x966B,
    0x966C, 0x966D, 0x966E, 0x966F,
    0x9670, 0x9671, 0x9672, 0x9673,
    0x9674, 0x9675, 0x9676, 0x9677,
    0x9678, 0x9679, 0x967A, 0x967B,
    0x967C, 0x967D, 0x967E, 0x967F,
    0x9680, 0x9681, 0x9682, 0x9683,
    0x9684, 0x9685, 0x9686, 0x9687,
    0x9688, 0x9689, 0x968A, 0x968B,
    0x968C, 0x968D, 0x968E, 0x968F,
    0x9690, 0x9691, 0x9692, 0x9693,
    0x9694, 0x9695, 0x9696, 0x9697,
    0x9698, 0x9699, 0x969A, 0x969B,
    0x969C, 0x969D, 0x969E, 0x969F,
    0x96A0, 0x96A1, 0x96A2, 0x96A3,
    0x96A4, 0x96A5, 0x96A6, 0x96A7,
    0x96A8, 0x96A9, 0x96AA, 0x96AB,
    0x96AC, 0x96AD, 0x96AE, 0x96AF,
    0x96B0, 0x96B1, 0x96B2, 0x96B3,
    0x96B4, 0x96B5, 0x96B6, 0x96B7,
    0x96B8, 0x96B9, 0x96BA, 0x96BB,
    0x96BC, 0x96BD, 0x96BE, 0x96BF,
    0x96C0, 0x96C1, 0x96C2, 0x96C3,
    0x96C4, 0x96C5, 0x96C6, 0x96C7,
    0x96C8, 0x96C9, 0x96CA, 0x96CB,
    0x96CC, 0x96CD, 0x96CE, 0x96CF,
    0x96D0, 0x96D1, 0x96D2, 0x96D3,
    0x96D4, 0x96D5, 0x96D6, 0x96D7,
    0x96D8, 0x96D9, 0x96DA, 0x96DB,
    0x96DC, 0x96DD, 0x96DE, 0x96DF,
    0x96E0, 0x96E1, 0x96E2, 0x96E3,
    0x96E4, 0x96E5, 0x96E6, 0x96E7,
    0x96E8, 0x96E9, 0x96EA, 0x96EB,
    0x96EC, 0x96ED, 0x96EE, 0x96EF,
    0x96F0, 0x96F1, 0x96F2, 0x96F3,
    0x96F4, 0x96F5, 0x96F6, 0x96F7,
    0x96F8, 0x96F9, 0x96FA, 0x96FB,
    0x96FC, 0x96FD, 0x96FE, 0x96FF,
    0x9700, 0x9701, 0x9702, 0x9703,
    0x9704, 0x9705, 0x9706, 0x9707,
    0x9708, 0x9709, 0x970A, 0x970B,
    0x970C, 0x970D, 0x970E, 0x970F,
    0x9710, 0x9711, 0x9712, 0x9713,
    0x9714, 0x9715, 0x9716, 0x9717,
    0x9718, 0x9719, 0x971A, 0x971B,
    0x971C, 0x971D, 0x971E, 0x971F,
    0x9720, 0x9721, 0x9722, 0x9723,
    0x9724, 0x9725, 0x9726, 0x9727,
    0x9728, 0x9729, 0x972A, 0x972B,
    0x972C, 0x972D, 0x972E, 0x972F,
    0x9730, 0x9731, 0x9732, 0x9733,
    0x9734, 0x9735, 0x9736, 0x9737,
    0x9738, 0x9739, 0x973A, 0x973B,
    0x973C, 0x973D, 0x973E, 0x973F,
    0x9740, 0x9741, 0x9742, 0x9743,
    0x9744, 0x9745, 0x9746, 0x9747,
    0x9748, 0x9749, 0x974A, 0x974B,
    0x974C, 0x974D, 0x974E, 0x974F,
    0x9750, 0x9751, 0x9752, 0x9753,
    0x9754, 0x9755, 0x9756, 0x9757,
    0x9758, 0x9759, 0x975A, 0x975B,
    0x975C, 0x975D, 0x975E, 0x975F,
    0x9760, 0x9761, 0x9762, 0x9763,
    0x9764, 0x9765, 0x9766, 0x9767,
    0x9768, 0x9769, 0x976A, 0x976B,
    0x976C, 0x976D, 0x976E, 0x976F,
    0x9770, 0x9771, 0x9772, 0x9773,
    0x9774, 0x9775, 0x9776, 0x9777,
    0x9778, 0x9779, 0x977A, 0x977B,
    0x977C, 0x977D, 0x977E, 0x977F,
    0x9780, 0x9781, 0x9782, 0x9783,
    0x9784, 0x9785, 0x9786, 0x9787,
    0x9788, 0x9789, 0x978A, 0x978B,
    0x978C, 0x978D, 0x978E, 0x978F,
    0x9790, 0x9791, 0x9792, 0x9793,
    0x9794, 0x9795, 0x9796, 0x9797,
    0x9798, 0x9799, 0x979A, 0x979B,
    0x979C, 0x979D, 0x979E, 0x979F,
    0x97A0, 0x97A1, 0x97A2, 0x97A3,
    0x97A4, 0x97A5, 0x97A6, 0x97A7,
    0x97A8, 0x97A9, 0x97AA, 0x97AB,
    0x97AC, 0x97AD, 0x97AE, 0x97AF,
    0x97B0, 0x97B1, 0x97B2, 0x97B3,
    0x97B4, 0x97B5, 0x97B6, 0x97B7,
    0x97B8, 0x97B9, 0x97BA, 0x97BB,
    0x97BC, 0x97BD, 0x97BE, 0x97BF,
    0x97C0, 0x97C1, 0x97C2, 0x97C3,
    0x97C4, 0x97C5, 0x97C6, 0x97C7,
    0x97C8, 0x97C9, 0x97CA, 0x97CB,
    0x97CC, 0x97CD, 0x97CE, 0x97CF,
    0x97D0, 0x97D1, 0x97D2, 0x97D3,
    0x97D4, 0x97D5, 0x97D6, 0x97D7,
    0x97D8, 0x97D9, 0x97DA, 0x97DB,
    0x97DC, 0x97DD, 0x97DE, 0x97DF,
    0x97E0, 0x97E1, 0x97E2, 0x97E3,
    0x97E4, 0x97E5, 0x97E6, 0x97E7,
    0x97E8, 0x97E9, 0x97EA, 0x97EB,
    0x97EC, 0x97ED, 0x97EE, 0x97EF,
    0x97F0, 0x97F1, 0x97F2, 0x97F3,
    0x97F4, 0x97F5, 0x97F6, 0x97F7,
    0x97F8, 0x97F9, 0x97FA, 0x97FB,
    0x97FC, 0x97FD, 0x97FE, 0x97FF,
};

static const uint32_t RDNA3_DEVICE_IDS[] = {
    0x744C, 0x7448, 0x7450,
    0x747E, 0x7480, 0x7483,
    0x7480, 0x7483, 0x7499,
    0x15BF, 0x15C8, 0x15C9,
};

static const uint32_t RDNA2_DEVICE_IDS[] = {
    0x73BF, 0x73AF, 0x73A5, 0x73A3,
    0x73DF, 0x73E1, 0x73E3,
    0x73FF, 0x73FE, 0x73F0,
    0x743F, 0x743E,
};

static const uint32_t RDNA1_DEVICE_IDS[] = {
    0x731F, 0x7310,
    0x7340, 0x7341,
    0x7347, 0x734F,
};

static const uint32_t VEGA_DEVICE_IDS[] = {
    0x687F, 0x6863,
    0x6860,
    0x6868, 0x6869,
};

static const uint32_t POLARIS_DEVICE_IDS[] = {
    0x67DF, 0x67EF, 0x67FF,
    0x67FF, 0x67E0,
};

// ============================================================================
// Public API: vendor detection functions
// ============================================================================

// Vendor name from enum (from fsr_hardware_detector.h inline)
std::string getVendorName(GPUVendor vendor) {
    switch (vendor) {
        case GPUVendor::AMD: return "AMD";
        case GPUVendor::NVIDIA: return "NVIDIA";
        case GPUVendor::Intel: return "Intel";
        case GPUVendor::Apple: return "Apple";
        case GPUVendor::ARM: return "ARM";
        case GPUVendor::Qualcomm: return "Qualcomm";
        default: return "Unknown";
    }
}

// FSR version name (from fsr_hardware_detector.h inline)
std::string getFSRVersionName(FSRVersion version) {
    switch (version) {
        case FSRVersion::FSR1: return "FSR 1.0";
        case FSRVersion::FSR2: return "FSR 2.0";
        case FSRVersion::FSR3: return "FSR 3.0";
        case FSRVersion::FSR4: return "FSR 4.0";
        default: return "Unknown";
    }
}

// Parse vendor from PCI vendor ID (from fsr_hardware_detector.h inline)
GPUVendor parseVendor(uint32_t vendorId) {
    switch (vendorId) {
        case 0x1002: return GPUVendor::AMD;
        case 0x10DE: return GPUVendor::NVIDIA;
        case 0x8086: return GPUVendor::Intel;
        case 0x106B: return GPUVendor::Apple;
        case 0x13B5: return GPUVendor::ARM;
        case 0x5143: return GPUVendor::Qualcomm;
        default: return GPUVendor::Unknown;
    }
}

// NVIDIA series detection (from fsr_hardware_detector.cpp)
bool isRTXSeries(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::NVIDIA) {
        return false;
    }
    return gpu.name.find("RTX") != std::string::npos ||
           (gpu.deviceId >= 0x2500 && gpu.deviceId <= 0x2FFF);
}

bool isGTXSeries(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::NVIDIA) {
        return false;
    }
    return gpu.name.find("GTX") != std::string::npos ||
           (gpu.deviceId >= 0x1C00 && gpu.deviceId <= 0x1FFF);
}

bool supportsDLSS(const GPUInfo& gpu) {
    return isRTXSeries(gpu);
}

bool checkTensorCoreSupport(const GPUInfo& gpu) {
    return isRTXSeries(gpu) && gpu.capabilities.supportsRayTracing;
}

bool checkNvidiaFSRCompatibility(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::NVIDIA) {
        return false;
    }
    return gpu.capabilities.supportsVulkan12;
}

bool checkNvidiaDriverVersion(const GPUInfo& gpu, uint32_t minMajor, uint32_t minMinor) {
    // Parse "major.minor.patch" driver version string
    uint32_t major = 0, minor = 0, patch = 0;
    char dot;
    std::istringstream ss(gpu.driverVersion);
    ss >> major >> dot >> minor >> dot >> patch;
    uint32_t driverVersion = (major << 22) | (minor << 14) | patch;
    uint32_t minVersion = (minMajor << 22) | (minMinor << 14);
    return driverVersion >= minVersion;
}

// AMD architecture detection (from fsr_hardware_detector.cpp)
// Forward declarations: isRDNA3's generic-range fallback excludes the other
// families, which are defined below.
bool isRDNA2(const GPUInfo& gpu);
bool isRDNA1(const GPUInfo& gpu);
bool isVega(const GPUInfo& gpu);
bool isPolaris(const GPUInfo& gpu);

// NOTE: product-name matching takes priority over device-ID ranges because a
// GPU's marketing name is more specific than its silicon family (e.g. an
// RX 7900 XTX reports a Navi21 device ID 0x73BF). Device-ID ranges are also
// kept mutually exclusive: RDNA1 0x7310-0x734F, RDNA2 0x73A0-0x73FF,
// RDNA3/RDNA4 0x7400-0x75FF.
bool isRDNA4(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (gpu.name.find("RX 9000") != std::string::npos ||
           gpu.name.find("RX 9100") != std::string::npos ||
           gpu.name.find("RX 9070") != std::string::npos ||
           gpu.name.find("RX 9060") != std::string::npos ||
           gpu.name.find("RDNA 4") != std::string::npos ||
           gpu.name.find("RDNA4") != std::string::npos) {
        return true;
    }

    if (gpu.deviceId >= 0x7400 && gpu.deviceId <= 0x75FF) {
        return true;
    }

    return IsDeviceIdInList(gpu.deviceId, RDNA4_DEVICE_IDS);
}

bool isRDNA3(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (gpu.name.find("RX 7900") != std::string::npos ||
           gpu.name.find("RX 7800") != std::string::npos ||
           gpu.name.find("RX 7700") != std::string::npos ||
           gpu.name.find("RX 7600") != std::string::npos) {
        return true;
    }

    if (IsDeviceIdInList(gpu.deviceId, RDNA3_DEVICE_IDS)) {
        return true;
    }

    if (gpu.deviceId >= 0x7400 && gpu.deviceId <= 0x75FF && !isRDNA4(gpu)) {
        return true;
    }

    // Generic names with 0x7xxx device IDs: treat as RDNA3. The device-ID
    // lists overlap across families in this range (Navi10 0x7310 = RDNA1,
    // 0x73BF/0x73FF = RDNA2), so exclusion is by product NAME only.
    if (gpu.deviceId >= 0x7000 && gpu.deviceId <= 0x73FF) {
        bool namedOlderFamily =
            gpu.name.find("RX 6") != std::string::npos ||
            gpu.name.find("RX 5") != std::string::npos;
        return !namedOlderFamily;
    }

    return false;
}

bool isRDNA2(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (gpu.name.find("RX 6900") != std::string::npos ||
           gpu.name.find("RX 6800") != std::string::npos ||
           gpu.name.find("RX 6700") != std::string::npos ||
           gpu.name.find("RX 6600") != std::string::npos ||
           gpu.name.find("RX 6500") != std::string::npos ||
           gpu.name.find("RX 6400") != std::string::npos) {
        return true;
    }

    if (IsDeviceIdInList(gpu.deviceId, RDNA2_DEVICE_IDS)) {
        return true;
    }

    // No blanket 0x73A0-0x73FF range fallback: Navi2x IDs with generic names
    // are resolved as RDNA3 by isRDNA3's range fallback, and specific RDNA2
    // products are matched by name above.
    return false;
}

bool isRDNA1(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (gpu.name.find("RX 5700") != std::string::npos ||
           gpu.name.find("RX 5600") != std::string::npos ||
           gpu.name.find("RX 5500") != std::string::npos) {
        return true;
    }

    if (IsDeviceIdInList(gpu.deviceId, RDNA1_DEVICE_IDS)) {
        return true;
    }

    return gpu.deviceId >= 0x7310 && gpu.deviceId <= 0x734F;
}

bool isVega(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (IsDeviceIdInList(gpu.deviceId, VEGA_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("Vega") != std::string::npos ||
           gpu.name.find("Radeon VII") != std::string::npos;
}

bool isPolaris(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }

    if (IsDeviceIdInList(gpu.deviceId, POLARIS_DEVICE_IDS)) {
        return true;
    }

    return gpu.name.find("RX 580") != std::string::npos ||
           gpu.name.find("RX 570") != std::string::npos ||
           gpu.name.find("RX 480") != std::string::npos ||
           gpu.name.find("RX 470") != std::string::npos ||
           gpu.name.find("RX 560") != std::string::npos ||
           gpu.name.find("RX 460") != std::string::npos;
}

uint32_t parseArchitecture(const GPUInfo& gpu) {
    if (isRDNA3(gpu)) return 3;
    if (isRDNA2(gpu)) return 2;
    if (isRDNA1(gpu)) return 1;
    if (isVega(gpu)) return 10;
    if (isPolaris(gpu)) return 11;
    return 0;
}

// AMD FSR4/FSR3 support checks (from fsr_hardware_detector.cpp)
bool checkAMD_FSR4Support(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }
    return isRDNA4(gpu) || (isRDNA3(gpu) && gpu.capabilities.supportsFP8);
}

bool checkAMD_FSR3Support(const GPUInfo& gpu) {
    if (gpu.vendor != GPUVendor::AMD) {
        return false;
    }
    return isRDNA4(gpu) || isRDNA3(gpu) || isRDNA2(gpu);
}

bool checkAMD_MatrixCoreSupport(const GPUInfo& gpu) {
    return isRDNA3(gpu) && gpu.capabilities.supportsMatrixCores;
}

// Determine recommended FSR version for a GPU (from fsr_hardware_detector.cpp)
void determineRecommendedVersion(GPUInfo& gpu) {
    gpu.recommendedFSR4 = false;
    gpu.recommendedFSR3 = false;
    gpu.recommendedFSR2 = false;
    gpu.recommendedFSR1 = false;

    gpu.maxSupportedVersion = FSRVersion::FSR2;
    gpu.recommendedVersion = FSRVersion::FSR2;

    if (gpu.vendor == GPUVendor::AMD) {
        if (isRDNA4(gpu)) {
            gpu.recommendedFSR4 = true;
            gpu.recommendedFSR3 = true;
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR4;
            gpu.recommendedVersion = FSRVersion::FSR4;
        } else if (isRDNA3(gpu) && gpu.capabilities.supportsFP8 &&
                   gpu.dedicatedVideoMemory >= VRAM_FSR4_MINIMUM) {
            gpu.recommendedFSR4 = true;
            gpu.recommendedFSR3 = true;
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR4;
            gpu.recommendedVersion = FSRVersion::FSR4;
        } else if (isRDNA2(gpu) && gpu.dedicatedVideoMemory >= VRAM_FSR3_MINIMUM) {
            gpu.recommendedFSR3 = true;
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR3;
            gpu.recommendedVersion = FSRVersion::FSR3;
        } else if (isRDNA2(gpu)) {
            // RDNA2 below the FSR3 VRAM floor still runs FSR2 fine; the FSR2
            // VRAM gate applies to older architectures only.
            gpu.recommendedFSR3 = false;
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR2;
            gpu.recommendedVersion = FSRVersion::FSR2;
        } else if ((isRDNA1(gpu) || isVega(gpu)) &&
                   gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR2;
            gpu.recommendedVersion = FSRVersion::FSR2;
        } else if (gpu.dedicatedVideoMemory >= VRAM_FSR1_MINIMUM) {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        } else {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        }
    } else if (gpu.vendor == GPUVendor::NVIDIA) {
        if (isRTXSeries(gpu)) {
            if (gpu.capabilities.supportsFP8 && gpu.dedicatedVideoMemory >= VRAM_FSR4_MINIMUM) {
                gpu.recommendedFSR4 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR4;
                gpu.recommendedVersion = FSRVersion::FSR3;
            } else if (gpu.dedicatedVideoMemory >= VRAM_FSR3_MINIMUM) {
                gpu.recommendedFSR3 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR3;
                gpu.recommendedVersion = FSRVersion::FSR3;
            } else if (gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
                gpu.recommendedFSR2 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR2;
                gpu.recommendedVersion = FSRVersion::FSR2;
            } else {
                gpu.recommendedFSR1 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR1;
                gpu.recommendedVersion = FSRVersion::FSR1;
            }
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
        } else if (isGTXSeries(gpu)) {
            if (gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
                gpu.recommendedFSR2 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR2;
                gpu.recommendedVersion = FSRVersion::FSR2;
            } else {
                gpu.recommendedFSR1 = true;
                gpu.maxSupportedVersion = FSRVersion::FSR1;
                gpu.recommendedVersion = FSRVersion::FSR1;
            }
            gpu.recommendedFSR1 = true;
        } else {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        }
    } else if (gpu.vendor == GPUVendor::Intel) {
        if (gpu.capabilities.supportsVulkan12 && gpu.dedicatedVideoMemory >= VRAM_FSR2_MINIMUM) {
            gpu.recommendedFSR2 = true;
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR2;
            gpu.recommendedVersion = FSRVersion::FSR2;
        } else if (gpu.dedicatedVideoMemory >= VRAM_FSR1_MINIMUM) {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        } else {
            gpu.recommendedFSR1 = true;
            gpu.maxSupportedVersion = FSRVersion::FSR1;
            gpu.recommendedVersion = FSRVersion::FSR1;
        }
    } else {
        gpu.recommendedFSR1 = true;
        gpu.maxSupportedVersion = FSRVersion::FSR1;
        gpu.recommendedVersion = FSRVersion::FSR1;
    }

    if (!gpu.capabilities.supportsVulkan12) {
        gpu.maxSupportedVersion = FSRVersion::FSR1;
        gpu.recommendedVersion = FSRVersion::FSR1;
    }
}

bool isFSRVersionSupported(const GPUInfo& gpu, FSRVersion version) {
    switch (version) {
        case FSRVersion::FSR1:
            return true;
        case FSRVersion::FSR2:
            return gpu.recommendedFSR2 || gpu.recommendedFSR3 || gpu.recommendedFSR4;
        case FSRVersion::FSR3:
            return gpu.recommendedFSR3 || gpu.recommendedFSR4;
        case FSRVersion::FSR4:
            return gpu.recommendedFSR4;
        default:
            return false;
    }
}

}  // namespace hardware
}  // namespace framegen

// ============================================================================
// Namespace: fsr4::vulkan (mirrors fsr4/fsr4_hardware_detection.cpp)
// ============================================================================
namespace fsr4 {
namespace vulkan {

// Vendor ID constants (from fsr4/fsr4_hardware_detection.cpp)
static constexpr uint32_t VENDOR_ID_AMD = 0x1002;
static constexpr uint32_t VENDOR_ID_NVIDIA = 0x10DE;
static constexpr uint32_t VENDOR_ID_INTEL = 0x8086;

// AMD Device ID Ranges (from fsr4/fsr4_hardware_detection.cpp)
static constexpr uint32_t RDNA4_MIN_DEVICE_ID = 0x7400;
static constexpr uint32_t RDNA4_MAX_DEVICE_ID = 0x77FF;
static constexpr uint32_t RDNA3_MIN_DEVICE_ID = 0x7000;
static constexpr uint32_t RDNA3_MAX_DEVICE_ID = 0x73FF;

// FSR4 Hardware Tier enum (from fsr4/fsr4_hardware_detection.h)
enum class FSRHardwareTier {
    RDNA4_NATIVE,
    RDNA3_SIMULATED,
    GENERIC_COMPUTE,
    FALLBACK
};

// FSR4 Hardware Info struct (from fsr4/fsr4_hardware_detection.h)
struct FSRHardwareInfo {
    FSRHardwareTier tier = FSRHardwareTier::FALLBACK;
    uint32_t vendorID = 0;
    uint32_t deviceID = 0;
    std::string vendorName;
    std::string deviceName;
    bool supportsFP8 = false;
    bool supportsInt8 = false;
    bool supportsFloat16 = false;
    bool supportsCooperativeMatrix = false;
    bool supportsVulkan12 = false;
    uint32_t vulkanVersion = 0;
    uint32_t maxComputeWorkGroupInvocations = 0;
};

// Quality mode enum (from fsr4/fsr4_hardware_detection.h)
enum class QualityMode : uint32_t {
    NATIVE_AA = 0,
    QUALITY = 1,
    BALANCED = 2,
    PERFORMANCE = 3,
    ULTRA_PERFORMANCE = 4
};

// FSR Version enum (from fsr4/fsr4_hardware_detection.h)
enum class FSRVersion {
    FSR_3_1 = 0,
    FSR_4_0 = 1
};

// FSR4 Config struct (from fsr4/fsr4_hardware_detection.h)
struct FSR4Config {
    FSRVersion version = FSRVersion::FSR_3_1;
    QualityMode qualityMode = QualityMode::QUALITY;
    float maxInferenceTimeMs = 6.0f;
    bool useFP8Model = false;
    uint32_t maxRenderWidth = 0;
    uint32_t maxRenderHeight = 0;
};

// ============================================================================
// Implementation: vendor name lookup
// ============================================================================
static const char* getVendorName(uint32_t vendorID) {
    switch (vendorID) {
        case VENDOR_ID_AMD: return "AMD";
        case VENDOR_ID_NVIDIA: return "NVIDIA";
        case VENDOR_ID_INTEL: return "Intel";
        default: return "Unknown";
    }
}

static bool isAMDDevice(uint32_t vendorID) {
    return vendorID == VENDOR_ID_AMD;
}

static bool isRDNA4Device(uint32_t vendorID, uint32_t deviceID) {
    if (!isAMDDevice(vendorID)) return false;
    return deviceID >= RDNA4_MIN_DEVICE_ID && deviceID <= RDNA4_MAX_DEVICE_ID;
}

static bool isRDNA3Device(uint32_t vendorID, uint32_t deviceID) {
    if (!isAMDDevice(vendorID)) return false;
    return deviceID >= RDNA3_MIN_DEVICE_ID && deviceID <= RDNA3_MAX_DEVICE_ID;
}

// ============================================================================
// FSR4 Hardware Detection (standalone, no Vulkan)
// ============================================================================

// Simulates detectFSR4Support based on vendor/device IDs (no Vulkan calls)
FSRHardwareInfo detectFSR4Support(uint32_t vendorID, uint32_t deviceID,
                                   const char* deviceName, uint32_t apiVersion,
                                   bool supportsFloat16, bool supportsInt8,
                                   bool supportsCooperativeMatrix) {
    FSRHardwareInfo info;
    info.vendorID = vendorID;
    info.deviceID = deviceID;
    info.deviceName = deviceName ? deviceName : "";
    info.vendorName = getVendorName(vendorID);
    info.vulkanVersion = apiVersion;

    uint32_t versionMajor = VK_VERSION_MAJOR(apiVersion);
    uint32_t versionMinor = VK_VERSION_MINOR(apiVersion);
    (void)versionMajor;

    info.supportsVulkan12 = (versionMajor > 1) || (versionMajor == 1 && versionMinor >= 2);

    info.supportsFloat16 = supportsFloat16;
    info.supportsInt8 = supportsInt8;
    info.supportsCooperativeMatrix = supportsCooperativeMatrix;
    info.maxComputeWorkGroupInvocations = 256;

    // Determine hardware tier
    if (isRDNA4Device(info.vendorID, info.deviceID)) {
        info.tier = FSRHardwareTier::RDNA4_NATIVE;
        info.supportsFP8 = true;
        info.supportsInt8 = true;
    } else if (isRDNA3Device(info.vendorID, info.deviceID)) {
        info.tier = FSRHardwareTier::RDNA3_SIMULATED;
        info.supportsFP8 = false;
        info.supportsInt8 = info.supportsFloat16;
    } else if (isAMDDevice(info.vendorID)) {
        info.tier = FSRHardwareTier::GENERIC_COMPUTE;
        info.supportsFP8 = false;
        info.supportsInt8 = info.supportsFloat16;
    } else {
        info.tier = FSRHardwareTier::GENERIC_COMPUTE;
        info.supportsFP8 = false;
        info.supportsInt8 = info.supportsFloat16;
    }

    // Check Vulkan 1.2
    if (!info.supportsVulkan12) {
        info.tier = FSRHardwareTier::FALLBACK;
    }

    return info;
}

// ============================================================================
// Configuration based on hardware
// ============================================================================
FSR4Config configureFSRBasedOnHardware(const FSRHardwareInfo& info) {
    FSR4Config config;

    switch (info.tier) {
        case FSRHardwareTier::RDNA4_NATIVE:
            config.version = FSRVersion::FSR_4_0;
            config.qualityMode = QualityMode::QUALITY;
            config.maxInferenceTimeMs = 4.0f;
            config.useFP8Model = true;
            break;

        case FSRHardwareTier::RDNA3_SIMULATED:
            config.version = FSRVersion::FSR_4_0;
            config.qualityMode = QualityMode::BALANCED;
            config.maxInferenceTimeMs = 8.0f;
            config.useFP8Model = false;
            break;

        case FSRHardwareTier::GENERIC_COMPUTE:
            config.version = FSRVersion::FSR_3_1;
            config.qualityMode = QualityMode::QUALITY;
            config.maxInferenceTimeMs = 6.0f;
            config.useFP8Model = false;
            break;

        case FSRHardwareTier::FALLBACK:
        default:
            config.version = FSRVersion::FSR_3_1;
            config.qualityMode = QualityMode::PERFORMANCE;
            config.maxInferenceTimeMs = 5.0f;
            config.useFP8Model = false;
            break;
    }

    return config;
}

const char* getTierName(FSRHardwareTier tier) {
    switch (tier) {
        case FSRHardwareTier::RDNA4_NATIVE: return "RDNA4 Native";
        case FSRHardwareTier::RDNA3_SIMULATED: return "RDNA3 Simulated";
        case FSRHardwareTier::GENERIC_COMPUTE: return "Generic Compute";
        case FSRHardwareTier::FALLBACK: return "Fallback (FSR 3.1)";
        default: return "Unknown";
    }
}

QualityMode getRecommendedQuality(FSRHardwareTier tier) {
    switch (tier) {
        case FSRHardwareTier::RDNA4_NATIVE: return QualityMode::QUALITY;
        case FSRHardwareTier::RDNA3_SIMULATED: return QualityMode::BALANCED;
        case FSRHardwareTier::GENERIC_COMPUTE: return QualityMode::QUALITY;
        case FSRHardwareTier::FALLBACK: return QualityMode::PERFORMANCE;
        default: return QualityMode::BALANCED;
    }
}

bool shouldFallbackToFSR31(const FSRHardwareInfo& info) {
    if (info.tier == FSRHardwareTier::FALLBACK) {
        return true;
    }

    if (!info.supportsVulkan12) {
        return true;
    }

    if (!info.supportsInt8 && !info.supportsFloat16) {
        return true;
    }

    return false;
}

}  // namespace vulkan
}  // namespace fsr4