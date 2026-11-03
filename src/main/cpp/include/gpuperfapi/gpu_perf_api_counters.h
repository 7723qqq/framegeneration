#ifndef GPU_PERF_API_GPU_PERF_API_COUNTERS_H_
#define GPU_PERF_API_GPU_PERF_API_COUNTERS_H_

#ifdef _WIN32
#pragma warning(push)
#pragma warning(disable : 4201)
#endif

#ifndef __cplusplus
#include <stdbool.h>
#endif

#ifndef GPU_PERF_API_COUNTERS_DECL
#ifdef _WIN32
#ifdef __cplusplus
#define GPU_PERF_API_COUNTERS_DECL extern "C" __declspec(dllimport)
#else
#define GPU_PERF_API_COUNTERS_DECL __declspec(dllimport)
#endif
#else
#define GPU_PERF_API_COUNTERS_DECL extern
#endif
#endif

#include "gpuperfapi/gpu_perf_api_types.h"

GPA_DEFINE_OBJECT(CounterContext)

#define GPA_COUNTER_LIB_FUNC_TABLE_MAJOR_VERSION 3

#define GPA_COUNTER_LIB_FUNC_TABLE_MINOR_VERSION (sizeof(struct _GpaCounterLibFuncTable))

typedef enum
{
    kGpaHwBlockCpf = 0,
    kGpaHwBlockIa,
    kGpaHwBlockVgt,
    kGpaHwBlockPa,
    kGpaHwBlockSc,
    kGpaHwBlockSpi,
    kGpaHwBlockSq,
    kGpaHwBlockSx,
    kGpaHwBlockTa,
    kGpaHwBlockTd,
    kGpaHwBlockTcp,
    kGpaHwBlockTcc,
    kGpaHwBlockTca,
    kGpaHwBlockDb,
    kGpaHwBlockCb,
    kGpaHwBlockGds,
    kGpaHwBlockSrbm,
    kGpaHwBlockGrbm,
    kGpaHwBlockGrbmse,
    kGpaHwBlockRlc,
    kGpaHwBlockDma,
    kGpaHwBlockMc,
    kGpaHwBlockCpg,
    kGpaHwBlockCpc,
    kGpaHwBlockWd,
    kGpaHwBlockTcs,
    kGpaHwBlockAtc,
    kGpaHwBlockAtcl2,
    kGpaHwBlockMcvml2,
    kGpaHwBlockEa,
    kGpaHwBlockRpb,
    kGpaHwBlockRmi,
    kGpaHwBlockUmcch,
    kGpaHwBlockGe,
    kGpaHwBlockGl1A,
    kGpaHwBlockGl1C,
    kGpaHwBlockGl1Cg,
    kGpaHwBlockGl2A,
    kGpaHwBlockGl2C,
    kGpaHwBlockCha,
    kGpaHwBlockChc,
    kGpaHwBlockChcg,
    kGpaHwBlockGus,
    kGpaHwBlockGcr,
    kGpaHwBlockPh,
    kGpaHwBlockUtcl1,
    kGpaHwBlockGedist,
    kGpaHwBlockGese,
    kGpaHwBlockDfmall,
    kGpaHwBlockSqWgp,
    kGpaHwBlockPc,
    kGpaHwBlockGl1XA,
    kGpaHwBlockGl1XC,
    kGpaHwBlockWgs,
    kGpaHwBlockEaCpwd,
    kGpaHwBlockEaSe,
    kGpaHwBlockCount,
} GpaHwBlock;

typedef enum
{
    kGpaShaderMaskPs,
    kGpaShaderMaskVs,
    kGpaShaderMaskGs,
    kGpaShaderMaskEs,
    kGpaShaderMaskHs,
    kGpaShaderMaskLs,
    kGpaShaderMaskCs,
    kGpaShaderMaskAll,
} GpaShaderMask;

typedef enum
{
    kGpaHardwareAttributeNumShaderEngines,
    kGpaHardwareAttributeNumShaderArrays,
    kGpaHardwareAttributeNumSimds,
    kGpaHardwareAttributeNumComputeUnits,
    kGpaHardwareAttributeNumRenderBackends,
    kGpaHardwareAttributeClocksPerPrimitive,
    kGpaHardwareAttributeNumPrimitivePipes,
    kGpaHardwareAttributeTimestampFrequency,
    kGpaHardwareAttributePeakVerticesPerClock,
    kGpaHardwareAttributePeakPrimitivesPerClock,
    kGpaHardwareAttributePeakPixelsPerClock,
    kGpaHardwareAttributeNumWavesPerSimd
} GpaHardwareAttributeType;

typedef struct _GpaHardwareAttribute
{
    GpaHardwareAttributeType gpa_hardware_attribute_type;
    GpaUInt32                gpa_hardware_attribute_value;
} GpaHardwareAttribute;

typedef struct _GpaCounterContextHardwareInfo
{
    GpaUInt32 vendor_id;
    GpaUInt32 device_id;
    GpaUInt32 revision_id;

    GpaHardwareAttribute* gpa_hardware_attributes;
    GpaUInt32             gpa_hardware_attribute_count;

} GpaCounterContextHardwareInfo;

typedef struct _GpaHwCounter
{
    bool is_timing_block;
    union
    {
        union
        {
            GpaUInt32 gpu_time_bottom_to_bottom_duration;
            GpaUInt32 gpu_time_bottom_to_bottom_start;
            GpaUInt32 gpu_time_bottom_to_bottom_end;
            GpaUInt32 gpu_time_top_to_bottom_duration;
            GpaUInt32 gpu_time_top_to_bottom_start;
            GpaUInt32 gpu_time_top_to_bottom_end;
        };

        struct
        {
            GpaHwBlock    gpa_hw_block;
            GpaUInt32     gpa_hw_block_instance;
            GpaUInt32     gpa_hw_block_event_id;
            GpaShaderMask gpa_shader_mask;
        };
    };

} GpaHwCounter;

typedef struct _GpaDerivedCounterInfo
{
    GpaHwCounter* gpa_hw_counters;
    GpaUInt32     gpa_hw_counter_count;
    GpaUsageType  counter_usage_type;

} GpaDerivedCounterInfo;

typedef struct _GpaCounterInfo
{
    bool is_derived_counter;
    union
    {
        GpaDerivedCounterInfo* gpa_derived_counter;
        GpaHwCounter*          gpa_hw_counter;
    };
} GpaCounterInfo;

typedef struct _GpaCounterParam
{
    bool is_derived_counter;
    union
    {
        const char*  derived_counter_name;
        GpaHwCounter gpa_hw_counter;
    };
} GpaCounterParam;

typedef struct _GpaPassCounter
{
    GpaUInt32  pass_index;
    GpaUInt32  counter_count;
    GpaUInt32* counter_indices;
} GpaPassCounter;

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetVersion(GpaUInt32* major_version,
                                                             GpaUInt32* minor_version,
                                                             GpaUInt32* build_number,
                                                             GpaUInt32* update_version);

typedef GpaStatus (*GpaCounterLibGetVersionPtrType)(GpaUInt32*, GpaUInt32*, GpaUInt32*, GpaUInt32*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetFuncTable(void* gpa_counter_lib_function_table);

typedef GpaStatus (*GpaCounterLibGetFuncTablePtrType)(void*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibOpenCounterContext(GpaApiType                    api,
                                                                     GpaSessionSampleType          sample_type,
                                                                     GpaCounterContextHardwareInfo gpa_counter_context_hardware_info,
                                                                     GpaOpenContextFlags           context_flags,
                                                                     GpaCounterContext*            gpa_virtual_context);

typedef GpaStatus (
    *GpaCounterLibOpenCounterContextPtrType)(GpaApiType, GpaSessionSampleType, GpaCounterContextHardwareInfo, GpaOpenContextFlags, GpaCounterContext*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibCloseCounterContext(const GpaCounterContext gpa_virtual_context);

typedef GpaStatus (*GpaCounterLibCloseCounterContextPtrType)(const GpaCounterContext);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetNumCounters(const GpaCounterContext gpa_virtual_context, GpaUInt32* gpa_counter_count);

typedef GpaStatus (*GpaCounterLibGetNumCountersPtrType)(const GpaCounterContext, GpaUInt32*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterName(const GpaCounterContext gpa_virtual_context,
                                                                 GpaUInt32               gpa_counter_index,
                                                                 const char**            gpa_counter_name);

typedef GpaStatus (*GpaCounterLibGetCounterNamePtrType)(const GpaCounterContext, GpaUInt32, const char**);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterIndex(const GpaCounterContext gpa_virtual_context,
                                                                  const GpaCounterParam*  gpa_counter_info,
                                                                  GpaUInt32*              gpa_counter_index);

typedef GpaStatus (*GpaCounterLibGetCounterIndexPtrType)(const GpaCounterContext, const GpaCounterParam*, GpaUInt32*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterGroup(const GpaCounterContext gpa_virtual_context,
                                                                  GpaUInt32               gpa_counter_index,
                                                                  const char**            gpa_counter_group);

typedef GpaStatus (*GpaCounterLibGetCounterGroupPtrType)(const GpaCounterContext, GpaUInt32, const char**);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterDescription(const GpaCounterContext gpa_virtual_context,
                                                                        GpaUInt32               gpa_counter_index,
                                                                        const char**            gpa_counter_description);

typedef GpaStatus (*GpaCounterLibGetCounterDescriptionPtrType)(const GpaCounterContext, GpaUInt32, const char**);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterDataType(const GpaCounterContext gpa_virtual_context,
                                                                     GpaUInt32               gpa_counter_index,
                                                                     GpaDataType*            gpa_counter_data_type);

typedef GpaStatus (*GpaCounterLibGetCounterDataTypePtrType)(const GpaCounterContext, GpaUInt32, GpaDataType*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterUsageType(const GpaCounterContext gpa_virtual_context,
                                                                      GpaUInt32               gpa_counter_index,
                                                                      GpaUsageType*           gpa_counter_usage_type);

typedef GpaStatus (*GpaCounterLibGetCounterUsageTypePtrType)(const GpaCounterContext, GpaUInt32, GpaUsageType*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterUuid(const GpaCounterContext gpa_virtual_context,
                                                                 GpaUInt32               gpa_counter_index,
                                                                 GpaUuid*                gpa_counter_uuid);

typedef GpaStatus (*GpaCounterLibGetCounterUuidPtrType)(const GpaCounterContext, GpaUInt32, GpaUuid*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterSampleType(const GpaCounterContext gpa_virtual_context,
                                                                       GpaUInt32               gpa_counter_index,
                                                                       GpaCounterSampleType*   gpa_counter_sample_type);

typedef GpaStatus (*GpaCounterLibGetCounterSampleTypePtrType)(const GpaCounterContext, GpaUInt32, GpaCounterSampleType*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCounterInfo(const GpaCounterContext gpa_virtual_context,
                                                                 GpaUInt32               gpa_counter_index,
                                                                 const GpaCounterInfo**  gpa_counter_info);

typedef GpaStatus (*GpaCounterLibGetCounterInfoPtrType)(const GpaCounterContext, GpaUInt32, const GpaCounterInfo**);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibComputeDerivedCounterResult(const GpaCounterContext gpa_virtual_context,
                                                                              GpaUInt32               gpa_derived_counter_index,
                                                                              const GpaUInt64*        gpa_hw_counter_result,
                                                                              GpaUInt32               gpa_hw_counter_result_count,
                                                                              GpaFloat64*             gpa_derived_counter_result);

typedef GpaStatus (*GpaCounterLibComputeDerivedCounterResultPtrType)(const GpaCounterContext, GpaUInt32, const GpaUInt64*, GpaUInt32, GpaFloat64*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetPassCount(const GpaCounterContext gpa_virtual_context,
                                                               const GpaUInt32*        gpa_counter_indices,
                                                               GpaUInt32               gpa_counter_count,
                                                               GpaUInt32*              number_of_pass_req);

typedef GpaStatus (*GpaCounterLibGetPassCountPtrType)(const GpaCounterContext, const GpaUInt32*, GpaUInt32, GpaUInt32*);

GPU_PERF_API_COUNTERS_DECL GpaStatus GpaCounterLibGetCountersByPass(const GpaCounterContext gpa_virtual_context,
                                                                    GpaUInt32               gpa_counter_count,
                                                                    const GpaUInt32*        gpa_counter_indices,
                                                                    GpaUInt32*              pass_count,
                                                                    GpaUInt32*              counter_by_pass_list,
                                                                    GpaPassCounter*         gpa_pass_counters);

typedef GpaStatus (*GpaCounterLibGetCountersByPassPtrType)(const GpaCounterContext, GpaUInt32, const GpaUInt32*, GpaUInt32*, GpaUInt32*, GpaPassCounter*);

#define GPA_COUNTER_LIB_FUNC(X)                 \
    X(GpaCounterLibGetVersion)                  \
    X(GpaCounterLibGetFuncTable)                \
    X(GpaCounterLibOpenCounterContext)          \
    X(GpaCounterLibCloseCounterContext)         \
    X(GpaCounterLibGetNumCounters)              \
    X(GpaCounterLibGetCounterName)              \
    X(GpaCounterLibGetCounterIndex)             \
    X(GpaCounterLibGetCounterGroup)             \
    X(GpaCounterLibGetCounterDescription)       \
    X(GpaCounterLibGetCounterDataType)          \
    X(GpaCounterLibGetCounterUsageType)         \
    X(GpaCounterLibGetCounterUuid)              \
    X(GpaCounterLibGetCounterSampleType)        \
    X(GpaCounterLibGetCounterInfo)              \
    X(GpaCounterLibComputeDerivedCounterResult) \
    X(GpaCounterLibGetPassCount)                \
    X(GpaCounterLibGetCountersByPass)

typedef struct _GpaCounterLibFuncTable
{
    GpaUInt32 gpa_counter_lib_major_version;
    GpaUInt32 gpa_counter_lib_minor_version;
#define GPA_COUNTER_LIB_DECLARE_FUNC_PTR(func) func##PtrType func;

    GPA_COUNTER_LIB_FUNC(GPA_COUNTER_LIB_DECLARE_FUNC_PTR)

#ifdef __cplusplus
    _GpaCounterLibFuncTable()
    {
        gpa_counter_lib_major_version = GPA_COUNTER_LIB_FUNC_TABLE_MAJOR_VERSION;
        gpa_counter_lib_minor_version = GPA_COUNTER_LIB_FUNC_TABLE_MINOR_VERSION;

#define GPA_COUNTER_LIB_ASSIGN_NULL(func) func = nullptr;
        GPA_COUNTER_LIB_FUNC(GPA_COUNTER_LIB_ASSIGN_NULL)
    }

    bool IsInit() const
    {
        bool is_init = true;

#define GPA_COUNTER_LIB_FUNC_IS_NULL(func) is_init &= nullptr != (func);
        GPA_COUNTER_LIB_FUNC(GPA_COUNTER_LIB_FUNC_IS_NULL)
        return is_init;
    }
#endif

} GpaCounterLibFuncTable;

#ifdef _WIN32
#pragma warning(pop)
#endif

#endif
