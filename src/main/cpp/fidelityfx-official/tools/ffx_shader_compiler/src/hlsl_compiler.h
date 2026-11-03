#pragma once

#include "compiler.h"

typedef HRESULT (*pD3DGetBlobPart)
    (LPCVOID pSrcData,
     SIZE_T SrcDataSize,
     D3D_BLOB_PART Part,
     UINT Flags,
     ID3DBlob** ppPart);

typedef HRESULT (*pD3DReflect)
    (LPCVOID pSrcData,
     SIZE_T SrcDataSize,
     REFIID pInterface,
     void** ppReflector);

struct HLSLDxcShaderBinary : public IShaderBinary
{
    CComPtr<IDxcResult> pResults;
    CComPtr<IDxcBlob>   pShader;

    uint8_t* BufferPointer() override;
    size_t   BufferSize() override;
};

struct HLSLFxcShaderBinary : public IShaderBinary
{
    CComPtr<ID3DBlob> pShader;

    uint8_t* BufferPointer() override;
    size_t   BufferSize() override;
};

class HLSLCompiler : public ICompiler
{
public:
    enum Backend
    {
        DXC,
        FXC
    };

public:
    HLSLCompiler(Backend            backend,
                 const std::string& dll,
                 const std::string& shaderPath,
                 const std::string& shaderName,
                 const std::string& shaderFileName,
                 const std::string& outputPath,
                 bool               disableLogs);
    ~HLSLCompiler();
    bool Compile(Permutation&                    permutation,
                 const std::vector<std::string>& arguments,
                 std::mutex&                     writeMutex) override;
    bool ExtractReflectionData(Permutation& permutation)                              override;
    void WriteBinaryHeaderReflectionData(FILE* fp, const Permutation& permutation, std::mutex& writeMutex) override;
    void WritePermutationHeaderReflectionStructMembers(FILE* fp) override;
    void WritePermutationHeaderReflectionData(FILE* fp, const Permutation& permutation) override;

private:
    bool CompileDXC(Permutation&                    permutation,
                    const std::vector<std::string>& arguments,
                    std::mutex&                     writeMutex);

    bool CompileFXC(Permutation&                    permutation,
                    const std::vector<std::string>& arguments,
                    std::mutex&                     writeMutex);

    bool ExtractDXCReflectionData(Permutation& permutation);
    bool ExtractFXCReflectionData(Permutation& permutation);

private:
    Backend                     m_backend;
    std::string                 m_Source;

    CComPtr<IDxcUtils>          m_DxcUtils;
    CComPtr<IDxcCompiler3>      m_DxcCompiler;
    CComPtr<IDxcIncludeHandler> m_DxcDefaultIncludeHandler;
    DxcCreateInstanceProc       m_DxcCreateInstanceFunc;

    pD3DCompile                 m_FxcD3DCompile;
    pD3DGetBlobPart             m_FxcD3DGetBlobPart;
    pD3DReflect                 m_FxcD3DReflect;

    HMODULE                     m_DllHandle;
};