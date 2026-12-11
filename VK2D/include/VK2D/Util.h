/// \file Util.h
/// \author Paolo Mazzon
/// \brief Utilities for in-engine use only
#include "VK2D/Structs.h"
#include <stdbool.h>
#include <stdio.h>
#include <vulkan/vulkan.h>

/// \brief Gets the vertex input information for VK2DVertexTexture (Uses static
/// variables to persist attached descriptions)
VkPipelineVertexInputStateCreateInfo vk2dIGetTextureVertexInputState();

/// \brief Gets the vertex input information for VK2DVertex3D (Uses static
/// variables to persist attached descriptions)
VkPipelineVertexInputStateCreateInfo vk2dIGetModelVertexInputState();

/// \brief Gets the vertex input information for the instancing pipeline
VkPipelineVertexInputStateCreateInfo vk2dIGetInstanceVertexInputState();

/// \brief Gets the vertex input information for the shadows pipeline
VkPipelineVertexInputStateCreateInfo vk2dIGetShadowsVertexInputState();

/// \brief Gets the vertex input information for VK2DVertexColour (Uses static
/// variables to persist attached descriptions)
VkPipelineVertexInputStateCreateInfo vk2dIGetColourVertexInputState();

/// \brief Prints a matrix
void vk2dIPrintMatrix(FILE *out, mat4 m, const char *prefix);

/// \brief Prints a UBO all fancy like
void vk2dIPrintUBO(FILE *out, VK2DUniformBufferObject ubo);

/// \brief Checks if a file exists
bool vk2dIFileExists(const char *filename);

/// \brief Loads a file into a buffer and returns it (as well as its size)
unsigned char *vk2dILoadFile(const char *filename, uint32_t *size);

/// \brief Copies a string
unsigned char *vk2dICopyBuffer(const void *buffer, int size);

/// \brief The internal texture creation function
VK2DTexture vk2dITextureFromInternal(const void *data, int size,
                                     bool mainThread);

/// \brief The internal model creation function
VK2DModel vk2dIModelFromInternal(const void *objFile, uint32_t objFileSize,
                                 VK2DTexture texture, bool mainThread);