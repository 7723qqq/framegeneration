#ifndef GPU_PERFORMANCE_API_GPU_PERF_API_FUNCTION_TYPES_H_
#define GPU_PERFORMANCE_API_GPU_PERF_API_FUNCTION_TYPES_H_

#include "gpuperfapi/gpu_perf_api_types.h"

typedef GpaStatus (*GpaGetVersionPtrType)(GpaUInt32*, GpaUInt32*, GpaUInt32*, GpaUInt32*);

typedef GpaStatus (*GpaGetFuncTablePtrType)(void*);

typedef void (*GpaLoggingCallbackPtrType)(GpaLoggingType, const char*);

typedef GpaStatus (*GpaRegisterLoggingCallbackPtrType)(GpaLoggingType, GpaLoggingCallbackPtrType);

typedef GpaStatus (*GpaInitializePtrType)(GpaInitializeFlags);

typedef GpaStatus (*GpaDestroyPtrType)();

typedef GpaStatus (*GpaOpenContextPtrType)(void*, GpaOpenContextFlags, GpaContextId*);

typedef GpaStatus (*GpaCloseContextPtrType)(GpaContextId);

typedef GpaStatus (*GpaGetSupportedSampleTypesPtrType)(GpaContextId, GpaContextSampleTypeFlags*);

typedef GpaStatus (*GpaGetDeviceAndRevisionIdPtrType)(GpaContextId, GpaUInt32*, GpaUInt32*);

typedef GpaStatus (*GpaGetDeviceNamePtrType)(GpaContextId, const char**);

typedef GpaStatus (*GpaUpdateDeviceInformationPtrType)(GpaContextId, GpaUInt32, GpaUInt32, GpaUInt32, GpaUInt32);

typedef GpaStatus (*GpaGetDeviceGenerationPtrType)(GpaContextId, GpaHwGeneration*);

typedef GpaStatus (*GpaGetDeviceMaxWaveSlotsPtrType)(GpaContextId, GpaUInt32*);

typedef GpaStatus (*GpaGetNumCountersPtrType)(GpaSessionId, GpaUInt32*);

typedef GpaStatus (*GpaGetCounterNamePtrType)(GpaSessionId, GpaUInt32, const char**);

typedef GpaStatus (*GpaGetCounterIndexPtrType)(GpaSessionId, const char*, GpaUInt32*);

typedef GpaStatus (*GpaGetCounterGroupPtrType)(GpaSessionId, GpaUInt32, const char**);

typedef GpaStatus (*GpaGetCounterDescriptionPtrType)(GpaSessionId, GpaUInt32, const char**);

typedef GpaStatus (*GpaGetCounterDataTypePtrType)(GpaSessionId, GpaUInt32, GpaDataType*);

typedef GpaStatus (*GpaGetCounterUsageTypePtrType)(GpaSessionId, GpaUInt32, GpaUsageType*);

typedef GpaStatus (*GpaGetCounterUuidPtrType)(GpaSessionId, GpaUInt32, GpaUuid*);

typedef GpaStatus (*GpaGetCounterSampleTypePtrType)(GpaSessionId, GpaUInt32, GpaCounterSampleType*);

typedef GpaStatus (*GpaGetDataTypeAsStrPtrType)(GpaDataType, const char**);

typedef GpaStatus (*GpaGetUsageTypeAsStrPtrType)(GpaUsageType, const char**);

typedef GpaStatus (*GpaCreateSessionPtrType)(GpaContextId, GpaSessionSampleType, GpaSessionId*);

typedef GpaStatus (*GpaDeleteSessionPtrType)(GpaSessionId);

typedef GpaStatus (*GpaBeginSessionPtrType)(GpaSessionId);

typedef GpaStatus (*GpaResetSessionPtrType)(GpaSessionId);

typedef GpaStatus (*GpaAbortSessionPtrType)(GpaSessionId);

typedef GpaStatus (*GpaSqttGetInstructionMaskPtrType)(GpaSessionId, GpaSqttInstructionFlags*);

typedef GpaStatus (*GpaSqttSetInstructionMaskPtrType)(GpaSessionId, GpaSqttInstructionFlags);

typedef GpaStatus (*GpaSqttGetComputeUnitIdPtrType)(GpaSessionId, GpaUInt32*);

typedef GpaStatus (*GpaSqttSetComputeUnitIdPtrType)(GpaSessionId, GpaUInt32);

typedef GpaStatus (*GpaSqttBeginPtrType)(GpaSessionId, void*);

typedef GpaStatus (*GpaSqttEndPtrType)(GpaSessionId, void*);

typedef GpaStatus (*GpaSqttGetSampleResultSizePtrType)(GpaSessionId, size_t*);

typedef GpaStatus (*GpaSqttGetSampleResultPtrType)(GpaSessionId, size_t, void*);

typedef GpaStatus (*GpaSpmSetSampleIntervalPtrType)(GpaSessionId, GpaUInt32);

typedef GpaStatus (*GpaSpmSetDurationPtrType)(GpaSessionId, GpaUInt32);

typedef GpaStatus (*GpaSpmBeginPtrType)(GpaSessionId, void*);

typedef GpaStatus (*GpaSpmEndPtrType)(GpaSessionId, void*);

typedef GpaStatus (*GpaSpmGetSampleResultSizePtrType)(GpaSessionId, size_t*);

typedef GpaStatus (*GpaSpmGetSampleResultPtrType)(GpaSessionId, size_t, void*);

typedef GpaStatus (*GpaSpmCalculateDerivedCountersPtrType)(GpaSessionId, GpaSpmData*, GpaUInt32, GpaUInt64*);

typedef GpaStatus (*GpaSqttSpmBeginPtrType)(GpaSessionId, void*);

typedef GpaStatus (*GpaSqttSpmEndPtrType)(GpaSessionId, void*);

typedef GpaStatus (*GpaEndSessionPtrType)(GpaSessionId);

typedef GpaStatus (*GpaEnableCounterPtrType)(GpaSessionId, GpaUInt32);

typedef GpaStatus (*GpaDisableCounterPtrType)(GpaSessionId, GpaUInt32);

typedef GpaStatus (*GpaEnableCounterByNamePtrType)(GpaSessionId, const char*);

typedef GpaStatus (*GpaDisableCounterByNamePtrType)(GpaSessionId, const char*);

typedef GpaStatus (*GpaEnableAllCountersPtrType)(GpaSessionId);

typedef GpaStatus (*GpaDisableAllCountersPtrType)(GpaSessionId);

typedef GpaStatus (*GpaGetPassCountPtrType)(GpaSessionId, GpaUInt32*);

typedef GpaStatus (*GpaGetNumEnabledCountersPtrType)(GpaSessionId, GpaUInt32*);

typedef GpaStatus (*GpaGetEnabledIndexPtrType)(GpaSessionId, GpaUInt32, GpaUInt32*);

typedef GpaStatus (*GpaIsCounterEnabledPtrType)(GpaSessionId, GpaUInt32);

typedef GpaStatus (*GpaBeginCommandListPtrType)(GpaSessionId, GpaUInt32, void*, GpaCommandListType, GpaCommandListId*);

typedef GpaStatus (*GpaEndCommandListPtrType)(GpaCommandListId);

typedef GpaStatus (*GpaBeginSamplePtrType)(GpaUInt32, GpaCommandListId);

typedef GpaStatus (*GpaEndSamplePtrType)(GpaCommandListId);

typedef GpaStatus (*GpaContinueSampleOnCommandListPtrType)(GpaUInt32, GpaCommandListId);

typedef GpaStatus (*GpaCopySecondarySamplesPtrType)(GpaCommandListId, GpaCommandListId, GpaUInt32, GpaUInt32*);

typedef GpaStatus (*GpaGetSampleCountPtrType)(GpaSessionId, GpaUInt32*);

typedef GpaStatus (*GpaGetSampleIdPtrType)(GpaSessionId, GpaUInt32, GpaUInt32*);

typedef GpaStatus (*GpaIsSessionCompletePtrType)(GpaSessionId);

typedef GpaStatus (*GpaIsPassCompletePtrType)(GpaSessionId, GpaUInt32);

typedef GpaStatus (*GpaGetSampleResultSizePtrType)(GpaSessionId, GpaUInt32, size_t*);

typedef GpaStatus (*GpaGetSampleResultPtrType)(GpaSessionId, GpaUInt32, size_t, void*);

typedef const char* (*GpaGetStatusAsStrPtrType)(GpaStatus);

#endif
