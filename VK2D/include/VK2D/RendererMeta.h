/// \file RendererMeta.h
/// \author Paolo Mazzon
/// \brief Declares functions only the internal renderer needs
#pragma once
#include <VK2D/Renderer.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************** Helper Functions ******************************/

// This is called when a render-target texture is created to make the renderer
// aware of it
void vk2dIRendererAddTarget(VK2DTexture tex);

// Called when a render-target texture is destroyed so the renderer can remove
// it from its list
void vk2dIRendererRemoveTarget(VK2DTexture tex);

// This is used when changing the render target to make sure the texture is
// either ready to be drawn itself or rendered to
void vk2dITransitionImageLayout(VkImage img, VkImageLayout old,
                                VkImageLayout new);

// Rebuilds the matrices for a given buffer and camera
void vk2dICameraUpdateUBO(VK2DUniformBufferObject *ubo, VK2DCameraSpec *camera,
                          int index);

// Flushes the data from a ubo to its respective buffer, frame being the
// swapchain buffer to flush
void vk2dIRendererFlushUBOBuffers();

// Grabs a preferred present mode if available returning FIFO if its unavailable
VkPresentModeKHR vk2dIRendererGetPresentMode(VkPresentModeKHR mode);

// Keeps track of a user shader in case the swapchain is reset, returns
// VK2D_ERROR if error
VK2DResult vk2dIRendererAddShader(VK2DShader shader);

// Stops tracking a user-created shader
void vk2dIRendererRemoveShader(VK2DShader shader);

// Hashes a list of descriptor set
bool vk2dISetsBound(VK2DRenderer gRenderer, VkPipelineLayout layout,
                    VkDescriptorSet *sets, uint32_t setCount);
void vk2dIRecordBoundSets(VK2DRenderer gRenderer, VkPipelineLayout layout,
                          VkDescriptorSet *sets, uint32_t setCount);

// Resets the bound pipeline information
void vk2dIRendererResetBoundPointers();

// Gets the size of the rendered surface
void vk2dIRendererGetSurfaceSize();

// Returns SPIR-V of the user shader and its size
const uint8_t *vk2dIRendererGetUserShader(uint32_t *size);

/****************************** Renderer Initialization/Destruction
 * ******************************/

void vk2dIRendererCreateDebug();
void vk2dIRendererDestroyDebug();
void vk2dIRendererCreateWindowSurface();
void vk2dIRendererDestroyWindowSurface();
void vk2dIRendererCreateSwapchain();
void vk2dIRendererDestroySwapchain();
void vk2dIRendererCreateDepthBuffer();
void vk2dIRendererDestroyDepthBuffer();
void vk2dIRendererCreateDescriptorBuffers();
void vk2dIRendererDestroyDescriptorBuffers();
void vk2dIRendererCreateColourResources();
void vk2dIRendererDestroyColourResources();
void vk2dIRendererCreateRenderPass();
void vk2dIRendererDestroyRenderPass();
void vk2dIRendererInitNuklear();
void vk2dIRendererQuitNuklear();
void vk2dIRendererResetNuklear();
void vk2dIRendererCreateDescriptorSetLayouts();
void vk2dIRendererDestroyDescriptorSetLayout();
void vk2dIRendererCreatePipelines();
void vk2dIRendererDestroyPipelines(bool preserveCustomPipes);
void vk2dIRendererCreateFrameBuffer();
void vk2dIRendererDestroyFrameBuffer();
void vk2dIRendererCreateUniformBuffers(bool newCamera);
void vk2dIRendererDestroyUniformBuffers();
void vk2dIRendererCreateSpriteBatching();
void vk2dIRendererDestroySpriteBatching();
void vk2dIRendererCreateDescriptorPool(bool preserveDescCons);
void vk2dIRendererDestroyDescriptorPool(bool preserveDescCons);
void vk2dIRendererCreateSynchronization();
void vk2dIRendererDestroySynchronization();
void vk2dIRendererCreateSampler();
void vk2dIRendererDestroySampler();
void vk2dIRendererCreateUnits();
void vk2dIRendererDestroyUnits();
void vk2dIRendererRefreshTargets();
void vk2dIRendererDestroyTargetsList();
void vk2dIRendererResetSwapchain();

/****************************** Back-end Drawing ******************************/

// Adds a copy of a given draw command for each active camera
void vk2dIRendererAddDrawCommand(VK2DDrawCommand *command);

// Resets current batch information
void vk2dIRendererResetBatch();

// Flushes the current batch if its necessary, pipe is the pipeline of the
// current draw command
void vk2dIRendererFlushBatchIfNeeded(VK2DPipeline pipe);

void vk2dIRendererDrawRaw(VkDescriptorSet *sets, uint32_t setCount,
                          VK2DPolygon poly, VK2DPipeline pipe, float x, float y,
                          float xscale, float yscale, float rot, float originX,
                          float originY, float lineWidth, float xInTex,
                          float yInTex, float texWidth, float texHeight,
                          VK2DCameraIndex cam);
void vk2dIRendererDrawRawShader(VkDescriptorSet *sets, uint32_t setCount,
                                VK2DTexture tex, VK2DPipeline pipe, float x,
                                float y, float xscale, float yscale, float rot,
                                float originX, float originY, float lineWidth,
                                float xInTex, float yInTex, float texWidth,
                                float texHeight, VK2DCameraIndex cam);
void vk2dIRendererDrawRawShadows(VkDescriptorSet set,
                                 VK2DShadowEnvironment shadowEnvironment,
                                 VK2DShadowObject object, vec4 colour,
                                 vec2 lightSource, VK2DCameraIndex cam);
void vk2dIRendererDrawRawInstanced(VkDescriptorSet *sets, uint32_t setCount,
                                   VK2DDrawInstance *instances, int count,
                                   VK2DCameraIndex cam);
void vk2dIRendererDraw(VkDescriptorSet *sets, uint32_t setCount,
                       VK2DPolygon poly, VK2DPipeline pipe, float x, float y,
                       float xscale, float yscale, float rot, float originX,
                       float originY, float lineWidth, float xInTex,
                       float yInTex, float texWidth, float texHeight);
void vk2dIRendererDrawShader(VkDescriptorSet *sets, uint32_t setCount,
                             VK2DTexture tex, VK2DPipeline pipe, float x,
                             float y, float xscale, float yscale, float rot,
                             float originX, float originY, float lineWidth,
                             float xInTex, float yInTex, float texWidth,
                             float texHeight);
void vk2dIRendererDrawShadows(VK2DShadowEnvironment shadowEnvironment,
                              vec4 colour, vec2 lightSource);
void vk2dIRendererDrawRaw3D(VkDescriptorSet *sets, uint32_t setCount,
                            VK2DModel model, VK2DPipeline pipe, float x,
                            float y, float z, float xscale, float yscale,
                            float zscale, float rot, vec3 axis, float originX,
                            float originY, float originZ, VK2DCameraIndex cam,
                            float lineWidth);
void vk2dIRendererDraw3D(VkDescriptorSet *sets, uint32_t setCount,
                         VK2DModel model, VK2DPipeline pipe, float x, float y,
                         float z, float xscale, float yscale, float zscale,
                         float rot, vec3 axis, float originX, float originY,
                         float originZ, float lineWidth);

#ifdef __cplusplus
}
#endif