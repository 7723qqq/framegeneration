#pragma once

#include "compiler.h"

struct GLSLShaderBinary : public IShaderBinary
{
    std::vector<uint8_t> spirv;

    uint8_t* BufferPointer() override;
    size_t   BufferSize() override;
};

class GLSLCompiler : public ICompiler
{
public:
    GLSLCompiler(const std::string& glslangExe,
                 const std::string& shaderPath,
                 const std::string& shaderName,
                 const std::string& shaderFileName,
                 const std::string& outputPath,
                 bool               disableLogs);
    ~GLSLCompiler();
    bool Compile(Permutation& permutation, const std::vector<std::string>& arguments, std::mutex& writeMutex) override;
    bool ExtractReflectionData(Permutation& permutation) override;
    void WriteBinaryHeaderReflectionData(FILE* fp, const Permutation& permutation, std::mutex& writeMutex) override;
    void WritePermutationHeaderReflectionStructMembers(FILE* fp) override;
    void WritePermutationHeaderReflectionData(FILE* fp, const Permutation& permutation) override;

private:
    std::string m_GlslangExe;
};