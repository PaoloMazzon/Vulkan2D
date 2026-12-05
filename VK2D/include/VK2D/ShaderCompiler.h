/// \brief Internal interface/abstraction for VK2D to compile slang shaders on
/// the fly
#pragma once
#include "VK2D/Opaque.h"
#include "VK2D/Structs.h"

#ifdef __cplusplus
extern "C" {
#endif

/// \brief Initializes the shader compiler subsystem
void _vk2dInitShaderCompiler();

/// \brief Shuts down the shader compiler subsystem
void _vk2dQuitShaderCompiler();

/// \brief Compiles a shader and returns the compiled spir-v in outBuffer and
/// size in outSize
/// \param shader Slang shader source code (NOT a filename, NOT null terminated)
/// \param shaderSize Size of the shader string in bytes
/// \param compiledShaders End-result spir-v code for both vertex and fragment
/// shaders
/// \return Returns false if this function fails.
bool _vk2dShaderCompile(const char *shader, uint32_t shaderSize,
                        VK2DCompiledShaders *compiledShaders);

#ifdef __cplusplus
};
#endif