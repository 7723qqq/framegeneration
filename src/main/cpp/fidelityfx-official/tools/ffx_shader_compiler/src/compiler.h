#pragma once

#include "pch.hpp"

struct IShaderBinary
{
    IShaderBinary()
    {
    }
    virtual ~IShaderBinary()
    {
    }

    virtual uint8_t* BufferPointer() = 0;
    virtual size_t   BufferSize()    = 0;
};

struct ShaderResourceInfo
{
    std::string name;
    uint32_t    binding;
    uint32_t    count;
    uint32_t    space;
};

struct IReflectionData
{
    IReflectionData()
    {
    }
    virtual ~IReflectionData()
    {
    }

    std::vector<ShaderResourceInfo> constantBuffers;            
    std::vector<ShaderResourceInfo> srvTextures;                
    std::vector<ShaderResourceInfo> uavTextures;                
    std::vector<ShaderResourceInfo> srvBuffers;                 
    std::vector<ShaderResourceInfo> uavBuffers;                 
    std::vector<ShaderResourceInfo> samplers;                   
    std::vector<ShaderResourceInfo> rtAccelerationStructures;   
};

struct Permutation
{
    uint32_t                            key = 0;                    
    std::string                         hashDigest;                 
    std::string                         name;                       
    std::string                         headerFileName;             
    std::vector<std::wstring>           defines;                    
    std::shared_ptr<IShaderBinary>      shaderBinary = nullptr;     
    std::shared_ptr<IReflectionData>    reflectionData = nullptr;   

    fs::path                            sourcePath;                 
    std::unordered_set<std::string>     dependencies;               
};

class ICompiler
{
protected:
    std::string m_ShaderPath;
    std::string m_ShaderName;
    std::string m_ShaderFileName;
    std::string m_OutputPath;
    bool        m_DisableLogs;

public:
    ICompiler(const std::string& shaderPath, const std::string& shaderName, const std::string& shaderFileName, const std::string& outputPath, bool disableLogs)
        : m_ShaderPath(shaderPath)
        , m_ShaderName(shaderName)
        , m_ShaderFileName(shaderFileName)
        , m_OutputPath(outputPath)
        , m_DisableLogs(disableLogs)
    {
    }
    virtual ~ICompiler()
    {
    }
    virtual bool Compile(Permutation&                    permutation,
                         const std::vector<std::string>& arguments,
                         std::mutex&                     writeMutex)                          = 0;
    virtual bool ExtractReflectionData(Permutation& permutation)                              = 0;
    virtual void WriteBinaryHeaderReflectionData(FILE* fp, const Permutation& permutation, std::mutex& writeMutex) = 0;
    virtual void WritePermutationHeaderReflectionStructMembers(FILE* fp)                                           = 0;
    virtual void WritePermutationHeaderReflectionData(FILE* fp, const Permutation& permutation)                    = 0;
};