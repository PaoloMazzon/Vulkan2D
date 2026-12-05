/// \file Shader.c
/// \author Paolo Mazzon
#include <stdlib.h>

#include "VK2D/Opaque.h"
#include "VK2D/Pipeline.h"
#include "VK2D/Renderer.h"
#include "VK2D/RendererMeta.h"
#include "VK2D/Shader.h"
#include "VK2D/ShaderCompiler.h"
#include "VK2D/Util.h"
#include "VK2D/Validation.h"

void vk2dIShaderBuildPipe(VK2DShader shader) {
	if (vk2dStatusFatal())
		return;
	VK2DRenderer renderer = vk2dRendererGetPointer();
	VkPipelineVertexInputStateCreateInfo textureVertexInfo =
	    vk2dIGetTextureVertexInputState();

	VkDescriptorSetLayout layout[] = {
	    renderer->dslBufferVP, renderer->dslSampler, renderer->dslTextureArray,
	    renderer->dslBufferUser};
	uint32_t layoutCount;
	if (shader->uniformSize != 0) {
		layoutCount = 4;
	} else {
		layoutCount = 3;
	}
	shader->pipe = vk2dPipelineCreate(
	    renderer->ld, renderer->renderPass, renderer->surfaceWidth,
	    renderer->surfaceHeight, shader->spvVert, shader->spvVertSize,
	    shader->spvFrag, shader->spvFragSize, layout, layoutCount,
	    &textureVertexInfo, true, renderer->config.msaa,
	    VK2D_PIPELINE_TYPE_USER_SHADER);
}

VK2DShader vk2dShaderFrom(const uint8_t *vertexShaderBuffer,
                          int vertexShaderBufferSize,
                          const uint8_t *fragmentShaderBuffer,
                          int fragmentShaderBufferSize,
                          uint32_t uniformBufferSize) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (vk2dStatusFatal() || gRenderer == NULL)
		return NULL;
	if (uniformBufferSize % 4 != 0) {
		vk2dRaise(
		    VK2D_STATUS_BAD_FORMAT,
		    "Uniform buffer size for shader is invalid, must be multiple of 4");
		return NULL;
	} else if (uniformBufferSize > gRenderer->limits.maxShaderBufferSize) {
		vk2dRaise(
		    VK2D_STATUS_BEYOND_LIMIT,
		    "Uniform buffer of size %i is greater than the maximum allowed "
		    "uniform buffer size of %i from vk2dRendererGetLimits",
		    uniformBufferSize, gRenderer->limits.maxShaderBufferSize);
		return NULL;
	}

	VK2DRenderer renderer = vk2dRendererGetPointer();

	if (renderer == NULL)
		return NULL;

	uint8_t *vertFile =
	    vk2dICopyBuffer(vertexShaderBuffer, vertexShaderBufferSize);
	if (vertFile == NULL)
		return NULL;

	uint8_t *fragFile =
	    vk2dICopyBuffer(fragmentShaderBuffer, fragmentShaderBufferSize);
	if (fragFile == NULL) {
		free(vertFile);
		return NULL;
	}
	VK2DLogicalDevice dev = vk2dRendererGetDevice();
	VK2DShader out = calloc(1, sizeof(struct VK2DShader_t));

	if (out != NULL) {
		out->spvFrag = fragFile;
		out->spvVert = vertFile;
		out->spvVertSize = vertexShaderBufferSize;
		out->spvFragSize = fragmentShaderBufferSize;
		out->uniformSize = uniformBufferSize;
		out->dev = dev;

		vk2dIRendererAddShader(out);
		vk2dIShaderBuildPipe(out);
	} else {
		vk2dRaise(VK2D_STATUS_OUT_OF_RAM, "Failed to allocate shader.");
	}

	return out;
}

VK2DShader vk2dSlangLoad(const char *slangFile) {
	uint32_t size;
	const char *file = (void *)vk2dILoadFile(slangFile, &size);

	if (!file) {
		return NULL;
	}

	VK2DCompiledShaders compiledShaders;
	if (!vk2dIShaderCompile(file, size, &compiledShaders)) {
		free((void *)file);
		return NULL;
	}
	free((void *)file);

	uint32_t vertShaderSize;
	const uint8_t *vertShader = vk2dIRendererGetUserShader(&vertShaderSize);
	VK2DShader shader = vk2dShaderFrom(
	    vertShader, vertShaderSize, (void *)compiledShaders.fragmentSpirv,
	    compiledShaders.fragmentSpirvSize, compiledShaders.userDataSize);
	free(compiledShaders.fragmentSpirv);
	return shader;
}

VK2DShader vk2dSlangFrom(const char *slangFile, int slangFileSize) {
	VK2DCompiledShaders compiledShaders;
	if (!vk2dIShaderCompile(slangFile, slangFileSize, &compiledShaders)) {
		return NULL;
	}

	uint32_t vertShaderSize;
	const uint8_t *vertShader = vk2dIRendererGetUserShader(&vertShaderSize);
	VK2DShader shader = vk2dShaderFrom(
	    vertShader, vertShaderSize, (void *)compiledShaders.fragmentSpirv,
	    compiledShaders.fragmentSpirvSize, compiledShaders.userDataSize);
	free(compiledShaders.fragmentSpirv);
	return shader;
}

void vk2dShaderFree(VK2DShader shader) {
	uint32_t i;
	if (vk2dRendererGetPointer() != NULL)
		vk2dIRendererRemoveShader(shader);
	if (shader != NULL) {
		vk2dPipelineFree(shader->pipe);
		free(shader->spvVert);
		free(shader->spvFrag);
		free(shader);
	}
}
