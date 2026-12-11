#pragma once
#include "VK2D/Structs.h"

#ifdef __cplusplus
extern "C" {
#endif

// Internal, main-thread resource management. Destruction follows the last
// recorded frame.
void vk2dIRendererRetire(void *resource, void (*destroy)(void *));
void vk2dIRendererCollectRetired(bool force);
bool vk2dIRendererUploadImage(VK2DImage image, const void *pixels, uint32_t x,
                              uint32_t y, uint32_t width, uint32_t height,
                              bool initial);
bool vk2dIRendererFlushUploads(void);
void vk2dIRendererDestroyUploads(void);
void vk2dIRendererCreatePipelineCache(void);
void vk2dIRendererDestroyPipelineCache(void);

#ifdef __cplusplus
}
#endif
