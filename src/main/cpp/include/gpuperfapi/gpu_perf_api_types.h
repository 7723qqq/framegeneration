#ifndef GPU_PERFORMANCE_API_GPU_PERF_API_TYPES_H_
#define GPU_PERFORMANCE_API_GPU_PERF_API_TYPES_H_

#include <limits.h>

#ifdef _WIN32
#include <Windows.h>
typedef HMODULE LibHandle;
typedef GUID    GpaUuid;
#else
typedef void* LibHandle;

typedef struct _GpaUuid
{
    unsigned int   data_1;
    unsigned short data_2;
    unsigned short data_3;
    unsigned char  data_4[8];

#ifdef __cplusplus

    bool operator==(const _GpaUuid& other_uuid) const
    {
        bool is_equal = true;
        is_equal &= data_1 == other_uuid.data_1;
        is_equal &= data_2 == other_uuid.data_2;
        is_equal &= data_3 == other_uuid.data_3;
        is_equal &= data_4[0] == other_uuid.data_4[0];
        is_equal &= data_4[1] == other_uuid.data_4[1];
        is_equal &= data_4[2] == other_uuid.data_4[2];
        is_equal &= data_4[3] == other_uuid.data_4[3];
        is_equal &= data_4[4] == other_uuid.data_4[4];
        is_equal &= data_4[5] == other_uuid.data_4[5];
        is_equal &= data_4[6] == other_uuid.data_4[6];
        is_equal &= data_4[7] == other_uuid.data_4[7];
        return is_equal;
    }
#endif
} GpaUuid;
#endif
static_assert(sizeof(GpaUuid) == 16, "GpaUuid is expected to be a 16-byte packed structure");

typedef float          GpaFloat32;
typedef double         GpaFloat64;
typedef unsigned char  GpaUInt8;
typedef unsigned short GpaUInt16;
typedef unsigned int   GpaUInt32;

#ifdef _WIN32
typedef unsigned __int64 GpaUInt64;
#else
#ifndef GPA_LIB_DECL
#ifdef __cplusplus
#define GPA_LIB_DECL extern "C"
#else
#define GPA_LIB_DECL
#endif
#endif

typedef unsigned long long GpaUInt64;

#ifndef UNREFERENCED_PARAMETER
#define UNREFERENCED_PARAMETER(x) (void)(x)
#endif

#define _strcmpi(a, b) strcasecmp(a, b)
#define _stricmp(a, b) strcasecmp(a, b)

#define strcpy_s(dst, ndst, src) strcpy(dst, src)
#define strcat_s(dst, ndst, src) strcat(dst, src)
#define strtok_s(a, b, c) strtok(a, b)
#define strnlen_s(a, b) strlen(a)
#define strncpy_s(a, b, c, d) strncpy(a, c, d)

#define wcscat_s(dest, dest_size, src) wcscat(dest, src)
#define wcscpy_s(dest, dest_size, src) wcscpy(dest, src)
#define wcsncpy_s(dest, dest_size, src, count) wcsncpy(dest, src, count)
#define wcsnlen_s(str, str_length) wcsnlen(str, str_length)

#ifndef TRUE
#define TRUE 1
#endif

#ifndef FALSE
#define FALSE 0
#endif

#endif

#define GPA_UINT32_MAX UINT_MAX

#define GPA_UINT64_MAX ULLONG_MAX

#define GPA_DEFINE_OBJECT(ObjectType) typedef struct _Gpa##ObjectType* Gpa##ObjectType;

GPA_DEFINE_OBJECT(ContextId)

GPA_DEFINE_OBJECT(SessionId)

GPA_DEFINE_OBJECT(CommandListId)

#define GPA_NULL_COMMAND_LIST NULL

typedef enum
{
    kGpaStatusOk                                    = 0,
    kGpaStatusResultNotReady                        = 1,
    kGpaStatusMax                                   = kGpaStatusResultNotReady,
    kGpaStatusErrorNullPointer                      = -1,
    kGpaStatusErrorContextNotOpen                   = -2,
    kGpaStatusErrorContextAlreadyOpen               = -3,
    kGpaStatusErrorIndexOutOfRange                  = -4,
    kGpaStatusErrorCounterNotFound                  = -5,
    kGpaStatusErrorAlreadyEnabled                   = -6,
    kGpaStatusErrorNoCountersEnabled                = -7,
    kGpaStatusErrorNotEnabled                       = -8,
    kGpaStatusErrorCommandListAlreadyEnded          = -9,
    kGpaStatusErrorCommandListAlreadyStarted        = -10,
    kGpaStatusErrorCommandListNotEnded              = -11,
    kGpaStatusErrorNotEnoughPasses                  = -12,
    kGpaStatusErrorSampleNotStarted                 = -13,
    kGpaStatusErrorSampleAlreadyStarted             = -14,
    kGpaStatusErrorSampleNotEnded                   = -15,
    kGpaStatusErrorCannotChangeCountersWhenSampling = -16,
    kGpaStatusErrorSessionNotFound                  = -17,
    kGpaStatusErrorSampleNotFound                   = -18,
    kGpaStatusErrorContextNotFound                  = -19,
    kGpaStatusErrorCommandListNotFound              = -20,
    kGpaStatusErrorReadingSampleResult              = -21,
    kGpaStatusErrorVariableNumberOfSamplesInPasses  = -22,
    kGpaStatusErrorFailed                           = -23,
    kGpaStatusErrorHardwareNotSupported             = -24,
    kGpaStatusErrorDriverNotSupported               = -25,
    kGpaStatusErrorApiNotSupported                  = -26,
    kGpaStatusErrorInvalidParameter                 = -27,
    kGpaStatusErrorLibLoadFailed                    = -28,
    kGpaStatusErrorLibLoadMajorVersionMismatch      = -29,
    kGpaStatusErrorLibLoadMinorVersionMismatch      = -30,
    kGpaStatusErrorGpaNotInitialized                = -31,
    kGpaStatusErrorGpaAlreadyInitialized            = -32,
    kGpaStatusErrorSampleInSecondaryCommandList     = -33,
    kGpaStatusErrorIncompatibleSampleTypes          = -34,
    kGpaStatusErrorSessionAlreadyStarted            = -35,
    kGpaStatusErrorSessionNotStarted                = -36,
    kGpaStatusErrorSessionNotEnded                  = -37,
    kGpaStatusErrorInvalidDataType                  = -38,
    kGpaStatusErrorInvalidCounterEquation           = -39,
    kGpaStatusErrorTimeout                          = -40,
    kGpaStatusErrorLibAlreadyLoaded                 = -41,
    kGpaStatusErrorOtherSessionActive               = -42,
    kGpaStatusErrorException                        = -43,
    kGpaStatusErrorInvalidCounterGroupData          = -44,
    kGpaStatusMin                                   = kGpaStatusErrorInvalidCounterGroupData,
    kGpaStatusInternal                              = 256,
} GpaStatus;

typedef GpaUInt32 GpaFlags;

typedef enum
{
    kGpaInitializeDefaultBit                  = 0,
    kGpaInitializeSimultaneousQueuesEnableBit = 0x01,
    kGpaInitializeEnableSqttBit =
        0x03
} GpaInitializeBits;

typedef GpaFlags GpaInitializeFlags;

typedef enum
{
    kGpaOpenContextDefaultBit =
        0,
    kGpaOpenContextHideDerivedCountersBit = 0x01,
    kGpaOpenContextHidePublicCountersBit  = kGpaOpenContextHideDerivedCountersBit,
    kGpaOpenContextClockModeNoneBit = 0x0008,
    kGpaOpenContextClockModePeakBit =
        0x0010,
    kGpaOpenContextClockModeMinMemoryBit =
        0x0020,
    kGpaOpenContextClockModeMinEngineBit =
        0x0040,
    kGpaOpenContextEnableHardwareCountersBit = 0x0080,

    kGpaOpenContextApiSpecificOptionsStart = 0x10000000,

} GpaOpenContextBits;

typedef GpaFlags GpaOpenContextFlags;

typedef enum
{
    kGpaDataTypeFloat64,
    kGpaDataTypeUint64,
    kGpaDataTypeLast
} GpaDataType;

typedef enum
{
    kGpaUsageTypeRatio,
    kGpaUsageTypePercentage,
    kGpaUsageTypeCycles,
    kGpaUsageTypeMilliseconds,
    kGpaUsageTypeBytes,
    kGpaUsageTypeItems,
    kGpaUsageTypeKilobytes,
    kGpaUsageTypeNanoseconds,
    kGpaUsageTypeLast
} GpaUsageType;

typedef enum
{
    kGpaLoggingNone                    = 0x00,
    kGpaLoggingError                   = 0x01,
    kGpaLoggingMessage                 = 0x02,
    kGpaLoggingErrorAndMessage         = kGpaLoggingError | kGpaLoggingMessage,
    kGpaLogErrorAndMessage             = kGpaLoggingErrorAndMessage,
    kGpaLoggingTrace                   = 0x04,
    kGpaLoggingErrorAndTrace           = kGpaLoggingError | kGpaLoggingTrace,
    kGpaLoggingMessageAndTrace         = kGpaLoggingMessage | kGpaLoggingTrace,
    kGpaLoggingErrorMessageAndTrace    = kGpaLoggingError | kGpaLoggingMessage | kGpaLoggingTrace,
    kGpaLoggingAll                     = 0xFF,
    kGpaLoggingDebugError              = 0x0100,
    kGpaLoggingDebugMessage            = 0x0200,
    kGpaLoggingDebugTrace              = 0x0400,
    kGpaLoggingDebugCounterDefinitions = 0x0800,
    kGpaLoggingInternal                = 0x1000,
    kGpaLoggingDebugAll                = 0xFF00
} GpaLoggingType;

typedef enum
{
    kGpaApiStart,
    kGpaApiDirectx11 = kGpaApiStart,
    kGpaApiDirectx12,
    kGpaApiOpengl,
    kGpaApiVulkan,
    kGpaApiNoSupport,
    kGpaApiLast
} GpaApiType;

typedef enum
{
    kGpaHwGenerationNone,
    kGpaHwGenerationNvidia,
    kGpaHwGenerationIntel,
    kGpaHwGenerationGfx6,
    kGpaHwGenerationSouthernIsland = kGpaHwGenerationGfx6,
    kGpaHwGenerationGfx7,
    kGpaHwGenerationSeaIsland = kGpaHwGenerationGfx7,
    kGpaHwGenerationGfx8,
    kGpaHwGenerationVolcanicIsland = kGpaHwGenerationGfx8,
    kGpaHwGenerationGfx9,
    kGpaHwGenerationGfx10,
    kGpaHwGenerationGfx103,
    kGpaHwGenerationGfx11,
    kGpaHwGenerationCdna,
    kGpaHwGenerationCdna2,
    kGpaHwGenerationCdna3,
    kGpaHwGenerationGfx12,
    kGpaHwGenerationLast
} GpaHwGeneration;

typedef enum
{
    kGpaCommandListNone,
    kGpaCommandListPrimary,
    kGpaCommandListSecondary,
    kGpaCommandListLast
} GpaCommandListType;

typedef enum
{
    kGpaCounterSampleTypeDiscrete  = 0x1,
    kGpaCounterSampleTypeStreaming = 0x2,
} GpaCounterSampleType;

typedef enum
{
    kGpaContextSampleTypeDiscreteCounter = 0x01,
    kGpaContextSampleTypeStreamingCounter =
        0x02,
    kGpaContextSampleTypeSqtt =
        0x04,
} GpaContextSampleTypeBits;

typedef GpaFlags GpaContextSampleTypeFlags;

typedef enum
{
    kGpaSessionSampleTypeDiscreteCounter,
    kGpaSessionSampleTypeStreamingCounter,
    kGpaSessionSampleTypeSqtt,
    kGpaSessionSampleTypeStreamingCounterAndSqtt,
    kGpaSessionSampleTypeLast
} GpaSessionSampleType;

typedef enum
{
    kGpaSqttInstructionTypeNone = 0x00,
    kGpaSqttInstructionTypeAll  = 0x7FFFFFFF,
} GpaSqttInstructionBits;

typedef GpaFlags GpaSqttInstructionFlags;

typedef struct GpaSpmCounterInfo
{
    GpaUInt32 gpu_block_id;
    GpaUInt32 gpu_block_instance;
    GpaUInt32 data_offset;
    GpaUInt32 event_index;
} GpaSpmCounterInfo;

typedef struct GpaSpmData
{
    GpaUInt32                number_of_timestamps;
    GpaUInt32                number_of_spm_counter_info;
    GpaUInt32                number_of_counter_data;
    GpaUInt32                number_of_bytes_per_counter_data;
    const GpaUInt64*         timestamps;
    const GpaSpmCounterInfo* spm_counter_info;
    const GpaUInt16* counter_data_16bit;
} GpaSpmData;

#endif
