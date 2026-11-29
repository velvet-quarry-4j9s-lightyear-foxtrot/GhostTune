#pragma once
// The few ONNX Runtime C API entries GhostSplit uses, declared by hand.
//
// ONNX Runtime's C API is a struct of function pointers (OrtApi) that is append-only and ABI-stable across
// releases: entry N is the same function in every 1.x runtime. We load the runtime at run time (dlopen /
// LoadLibrary) from the GhostSplit models folder, so the plugin never links against it and works without it
// installed (it just asks to download it). Indices match onnxruntime_c_api.h; GhostSplitTest checks them
// against a real runtime (calls, results and errors) on every CI run.
#include <cstddef>
#include <cstdint>

#if defined (_WIN32)
 #define ORT_CALL __stdcall
 using ORTCHAR_T = wchar_t;
#else
 #define ORT_CALL
 using ORTCHAR_T = char;
#endif

namespace gsp::ort
{
struct OrtStatus; struct OrtEnv; struct OrtSession; struct OrtSessionOptions; struct OrtRunOptions; struct OrtValue;
struct OrtMemoryInfo; struct OrtAllocator; struct OrtTypeInfo; struct OrtTensorTypeAndShapeInfo;

enum { LoggingWarning = 2, LoggingError = 3, GraphOptAll = 99, ExecSequential = 0, ElementFloat = 1, ArenaAllocator = 1, MemTypeDefault = 0 };

struct Api
{
    void* unused_CreateStatus; // 0
    void* unused_GetErrorCode; // 1
    const char* (ORT_CALL* GetErrorMessage) (const OrtStatus*); // 2
    OrtStatus* (ORT_CALL* CreateEnv) (int logLevel, const char* logid, OrtEnv** out); // 3
    void* unused_CreateEnvWithCustomLogger; // 4
    void* unused_EnableTelemetryEvents; // 5
    void* unused_DisableTelemetryEvents; // 6
    OrtStatus* (ORT_CALL* CreateSession) (const OrtEnv*, const ORTCHAR_T* path, const OrtSessionOptions*, OrtSession** out); // 7
    void* unused_CreateSessionFromArray; // 8
    OrtStatus* (ORT_CALL* Run) (OrtSession*, const OrtRunOptions*, const char* const* inputNames, const OrtValue* const* inputs, size_t numInputs, const char* const* outputNames, size_t numOutputs, OrtValue** outputs); // 9
    OrtStatus* (ORT_CALL* CreateSessionOptions) (OrtSessionOptions** out); // 10
    void* unused_SetOptimizedModelFilePath; // 11
    void* unused_CloneSessionOptions; // 12
    OrtStatus* (ORT_CALL* SetSessionExecutionMode) (OrtSessionOptions*, int mode); // 13
    void* unused_EnableProfiling; // 14
    void* unused_DisableProfiling; // 15
    void* unused_EnableMemPattern; // 16
    void* unused_DisableMemPattern; // 17
    void* unused_EnableCpuMemArena; // 18
    void* unused_DisableCpuMemArena; // 19
    void* unused_SetSessionLogId; // 20
    void* unused_SetSessionLogVerbosityLevel; // 21
    void* unused_SetSessionLogSeverityLevel; // 22
    OrtStatus* (ORT_CALL* SetSessionGraphOptimizationLevel) (OrtSessionOptions*, int level); // 23
    OrtStatus* (ORT_CALL* SetIntraOpNumThreads) (OrtSessionOptions*, int n); // 24
    OrtStatus* (ORT_CALL* SetInterOpNumThreads) (OrtSessionOptions*, int n); // 25
    void* unused_CreateCustomOpDomain; // 26
    void* unused_CustomOpDomain_Add; // 27
    void* unused_AddCustomOpDomain; // 28
    void* unused_RegisterCustomOpsLibrary; // 29
    OrtStatus* (ORT_CALL* SessionGetInputCount) (const OrtSession*, size_t* out); // 30
    OrtStatus* (ORT_CALL* SessionGetOutputCount) (const OrtSession*, size_t* out); // 31
    void* unused_SessionGetOverridableInitializerCount; // 32
    OrtStatus* (ORT_CALL* SessionGetInputTypeInfo) (const OrtSession*, size_t index, OrtTypeInfo** out); // 33
    void* unused_SessionGetOutputTypeInfo; // 34
    void* unused_SessionGetOverridableInitializerTypeInfo; // 35
    OrtStatus* (ORT_CALL* SessionGetInputName) (const OrtSession*, size_t index, OrtAllocator*, char** out); // 36
    OrtStatus* (ORT_CALL* SessionGetOutputName) (const OrtSession*, size_t index, OrtAllocator*, char** out); // 37
    void* unused_SessionGetOverridableInitializerName; // 38
    OrtStatus* (ORT_CALL* CreateRunOptions) (OrtRunOptions** out); // 39
    void* unused_RunOptionsSetRunLogVerbosityLevel; // 40
    void* unused_RunOptionsSetRunLogSeverityLevel; // 41
    void* unused_RunOptionsSetRunTag; // 42
    void* unused_RunOptionsGetRunLogVerbosityLevel; // 43
    void* unused_RunOptionsGetRunLogSeverityLevel; // 44
    void* unused_RunOptionsGetRunTag; // 45
    OrtStatus* (ORT_CALL* RunOptionsSetTerminate) (OrtRunOptions*); // 46
    void* unused_RunOptionsUnsetTerminate; // 47
    void* unused_CreateTensorAsOrtValue; // 48
    OrtStatus* (ORT_CALL* CreateTensorWithDataAsOrtValue) (const OrtMemoryInfo*, void* data, size_t bytes, const int64_t* shape, size_t shapeLen, int elementType, OrtValue** out); // 49
    void* unused_IsTensor; // 50
    OrtStatus* (ORT_CALL* GetTensorMutableData) (OrtValue*, void** out); // 51
    void* unused_FillStringTensor; // 52
    void* unused_GetStringTensorDataLength; // 53
    void* unused_GetStringTensorContent; // 54
    OrtStatus* (ORT_CALL* CastTypeInfoToTensorInfo) (const OrtTypeInfo*, const OrtTensorTypeAndShapeInfo** out); // 55
    void* unused_GetOnnxTypeFromTypeInfo; // 56
    void* unused_CreateTensorTypeAndShapeInfo; // 57
    void* unused_SetTensorElementType; // 58
    void* unused_SetDimensions; // 59
    void* unused_GetTensorElementType; // 60
    OrtStatus* (ORT_CALL* GetDimensionsCount) (const OrtTensorTypeAndShapeInfo*, size_t* out); // 61
    OrtStatus* (ORT_CALL* GetDimensions) (const OrtTensorTypeAndShapeInfo*, int64_t* dims, size_t len); // 62
    void* unused_GetSymbolicDimensions; // 63
    void* unused_GetTensorShapeElementCount; // 64
    OrtStatus* (ORT_CALL* GetTensorTypeAndShape) (const OrtValue*, OrtTensorTypeAndShapeInfo** out); // 65
    void* unused_GetTypeInfo; // 66
    void* unused_GetValueType; // 67
    void* unused_CreateMemoryInfo; // 68
    OrtStatus* (ORT_CALL* CreateCpuMemoryInfo) (int allocatorType, int memType, OrtMemoryInfo** out); // 69
    void* unused_CompareMemoryInfo; // 70
    void* unused_MemoryInfoGetName; // 71
    void* unused_MemoryInfoGetId; // 72
    void* unused_MemoryInfoGetMemType; // 73
    void* unused_MemoryInfoGetType; // 74
    void* unused_AllocatorAlloc; // 75
    OrtStatus* (ORT_CALL* AllocatorFree) (OrtAllocator*, void* p); // 76
    void* unused_AllocatorGetInfo; // 77
    OrtStatus* (ORT_CALL* GetAllocatorWithDefaultOptions) (OrtAllocator** out); // 78
    void* unused_AddFreeDimensionOverride; // 79
    void* unused_GetValue; // 80
    void* unused_GetValueCount; // 81
    void* unused_CreateValue; // 82
    void* unused_CreateOpaqueValue; // 83
    void* unused_GetOpaqueValue; // 84
    void* unused_KernelInfoGetAttribute_float; // 85
    void* unused_KernelInfoGetAttribute_int64; // 86
    void* unused_KernelInfoGetAttribute_string; // 87
    void* unused_KernelContext_GetInputCount; // 88
    void* unused_KernelContext_GetOutputCount; // 89
    void* unused_KernelContext_GetInput; // 90
    void* unused_KernelContext_GetOutput; // 91
    void (ORT_CALL* ReleaseEnv) (OrtEnv*); // 92
    void (ORT_CALL* ReleaseStatus) (OrtStatus*); // 93
    void (ORT_CALL* ReleaseMemoryInfo) (OrtMemoryInfo*); // 94
    void (ORT_CALL* ReleaseSession) (OrtSession*); // 95
    void (ORT_CALL* ReleaseValue) (OrtValue*); // 96
    void (ORT_CALL* ReleaseRunOptions) (OrtRunOptions*); // 97
    void (ORT_CALL* ReleaseTypeInfo) (OrtTypeInfo*); // 98
    void (ORT_CALL* ReleaseTensorTypeAndShapeInfo) (OrtTensorTypeAndShapeInfo*); // 99
    void (ORT_CALL* ReleaseSessionOptions) (OrtSessionOptions*); // 100
};

struct ApiBase
{
    const Api* (ORT_CALL* GetApi) (uint32_t version);
    const char* (ORT_CALL* GetVersionString) ();
};

using GetApiBaseFn = const ApiBase* (ORT_CALL*) ();
constexpr uint32_t kApiVersion = 11; // anything >= ORT 1.11 (2022) works
} // namespace gsp::ort
