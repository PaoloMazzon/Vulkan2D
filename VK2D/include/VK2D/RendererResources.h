#pragma once
#include "VK2D/Structs.h"

#ifdef __cplusplus
extern "C" {
#endif

// Internal, main-thread resource management. Destruction follows the last
// recorded frame.
void _vk2dRendererRetire(void *resource, void (*destroy)(void *));
void _vk2dRendererCollectRetired(bool force);
bool _vk2dRendererUploadImage(VK2DImage image, const void *pixels, uint32_t x,
                              uint32_t y, uint32_t width, uint32_t height,
                              bool initial);
bool _vk2dRendererFlushUploads(void);
void _vk2dRendererDestroyUploads(void);
void _vk2dRendererCreatePipelineCache(void);
void _vk2dRendererDestroyPipelineCache(void);

#ifdef __cplusplus
}
#endif
