#include "VK2D/RendererResources.h"
#include "VK2D/Buffer.h"
#include "VK2D/Logger.h"
#include "VK2D/LogicalDevice.h"
#include "VK2D/Opaque.h"
#include "VK2D/Renderer.h"
#include "VK2D/Validation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct VK2DRetiredResource {
  void *resource;
  void (*destroy)(void *);
  uint64_t serial;
  struct VK2DRetiredResource *next;
};

struct VK2DUpload {
  VK2DBuffer staging;
  void *mapped;
  VkDeviceSize used;
  VkCommandBuffer commandBuffer;
  VkFence fence;
  bool pending;
  bool recording;
  struct VK2DUpload *next;
};

void _vk2dRendererRetire(void *resource, void (*destroy)(void *)) {
  if (resource == NULL) return;
  VK2DRenderer renderer = vk2dRendererGetPointer();
  if (renderer == NULL) return;
  if (renderer->shuttingDown || renderer->destroyingResources) {
    destroy(resource);
    return;
  }
  struct VK2DRetiredResource *entry = malloc(sizeof(*entry));
  if (entry == NULL) {
    vk2dRaise(VK2D_STATUS_OUT_OF_RAM, "Failed to queue resource retirement.");
    return; // Retaining the allocation is safer than destroying an in-flight resource.
  }
  *entry = (struct VK2DRetiredResource){resource, destroy, renderer->submittedSerial + 1,
                                        renderer->retiredResources};
  renderer->retiredResources = entry;
}

void _vk2dRendererCollectRetired(bool force) {
  VK2DRenderer renderer = vk2dRendererGetPointer();
  renderer->destroyingResources = true;
  struct VK2DRetiredResource **link = &renderer->retiredResources;
  while (*link != NULL) {
    struct VK2DRetiredResource *entry = *link;
    if (force || entry->serial <= renderer->completedSerial) {
      *link = entry->next;
      entry->destroy(entry->resource);
      free(entry);
    } else {
      link = &entry->next;
    }
  }
  renderer->destroyingResources = false;
}

bool _vk2dRendererFlushUploads(void) {
  VK2DRenderer renderer = vk2dRendererGetPointer();
  for (struct VK2DUpload *upload = renderer->uploads; upload != NULL; upload = upload->next) {
    if (!upload->recording) continue;
    if (vmaFlushAllocation(renderer->vma, upload->staging->mem, 0, upload->used) != VK_SUCCESS ||
        vkEndCommandBuffer(upload->commandBuffer) != VK_SUCCESS ||
        vkResetFences(renderer->ld->dev, 1, &upload->fence) != VK_SUCCESS) {
      vk2dRaise(VK2D_STATUS_VULKAN_ERROR, "Failed to finish texture uploads.");
      return false;
    }
    VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                           .commandBufferCount = 1,
                           .pCommandBuffers = &upload->commandBuffer};
    if (vkQueueSubmit(renderer->ld->queue, 1, &submit, upload->fence) != VK_SUCCESS) {
      vk2dRaise(VK2D_STATUS_VULKAN_ERROR, "Failed to submit texture uploads.");
      return false;
    }
    upload->recording = false;
    upload->pending = true;
    renderer->stats.uploadSubmissions++;
    renderer->stats.uploadedBytes += upload->used;
  }
  return true;
}

static struct VK2DUpload *beginUpload(VkDeviceSize size) {
  VK2DRenderer renderer = vk2dRendererGetPointer();
  for (struct VK2DUpload *upload = renderer->uploads; upload != NULL; upload = upload->next) {
    if (upload->recording) {
      if (size <= upload->staging->size - upload->used) return upload;
      if (!_vk2dRendererFlushUploads()) return NULL;
      break;
    }
  }
  struct VK2DUpload *upload = renderer->uploads;
  struct VK2DUpload *idle = NULL, *oldest = NULL;
  unsigned int count = 0;
  for (; upload != NULL; upload = upload->next) {
    count++;
    oldest = upload;
    if (upload->pending) {
      VkResult result = vkGetFenceStatus(renderer->ld->dev, upload->fence);
      if (result == VK_NOT_READY) continue;
      if (result != VK_SUCCESS) {
        vk2dRaise(VK2D_STATUS_VULKAN_ERROR, "Failed to check upload fence (%i).", result);
        return NULL;
      }
      upload->pending = false;
    }
    idle = upload;
    if (upload->staging->size >= size) break;
  }
  if (upload == NULL) upload = idle;
  // Bound staging memory during large loading bursts. Wait only for this batch's fence.
  if (upload == NULL && count >= 2 * VK2D_MAX_FRAMES_IN_FLIGHT) {
    upload = oldest;
    VkResult result = vkWaitForFences(renderer->ld->dev, 1, &upload->fence, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS) {
      vk2dRaise(VK2D_STATUS_VULKAN_ERROR, "Failed to recycle upload batch (%i).", result);
      return NULL;
    }
    upload->pending = false;
  }
  if (upload == NULL) {
    upload = calloc(1, sizeof(*upload));
    if (upload == NULL) {
      vk2dRaise(VK2D_STATUS_OUT_OF_RAM, "Failed to allocate upload batch.");
      return NULL;
    }
    // Link before allocation so failed initialization is cleaned up during renderer shutdown.
    upload->next = renderer->uploads;
    renderer->uploads = upload;
    upload->commandBuffer = vk2dLogicalDeviceGetCommandBuffer(renderer->ld, true);
    upload->fence = vk2dLogicalDeviceGetFence(renderer->ld, 0);
    if (vk2dStatusFatal()) return NULL;
  }
  if (upload->staging == NULL || upload->staging->size < size) {
    VkDeviceSize capacity = renderer->options.vramPageSize;
    if (capacity < size) capacity = size;
    VK2DBuffer staging = vk2dBufferCreate(renderer->ld, capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
    if (staging == NULL) return NULL;
    void *mapped = NULL;
    if (vmaMapMemory(renderer->vma, staging->mem, &mapped) != VK_SUCCESS) {
      vk2dBufferFree(staging);
      vk2dRaise(VK2D_STATUS_VULKAN_ERROR, "Failed to map upload staging buffer.");
      return NULL;
    }
    if (upload->staging != NULL) {
      // Its fence completed above; the old staging allocation has no recorded-frame users.
      if (upload->mapped != NULL) vmaUnmapMemory(renderer->vma, upload->staging->mem);
      vmaDestroyBuffer(renderer->vma, upload->staging->buf, upload->staging->mem);
      free(upload->staging);
    }
    upload->staging = staging;
    upload->mapped = mapped;
  }
  VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                    .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  if (vkResetCommandBuffer(upload->commandBuffer, 0) != VK_SUCCESS ||
      vkBeginCommandBuffer(upload->commandBuffer, &begin) != VK_SUCCESS) {
    vk2dRaise(VK2D_STATUS_VULKAN_ERROR, "Failed to begin upload batch.");
    return NULL;
  }
  upload->used = 0;
  upload->recording = true;
  return upload;
}

bool _vk2dRendererUploadImage(VK2DImage image, const void *pixels, uint32_t x, uint32_t y,
                              uint32_t width, uint32_t height, bool initial) {
  VkDeviceSize size = (VkDeviceSize)width * height * 4;
  struct VK2DUpload *upload = beginUpload(size);
  if (upload == NULL) return false;
  memcpy((uint8_t *)upload->mapped + upload->used, pixels, (size_t)size);
  VkImageMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                                  .srcAccessMask = initial ? 0 : VK_ACCESS_SHADER_READ_BIT,
                                  .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                                  .oldLayout = initial ? VK_IMAGE_LAYOUT_UNDEFINED
                                                       : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                  .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                  .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                  .image = image->img,
                                  .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
  vkCmdPipelineBarrier(upload->commandBuffer,
                       initial ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                               : VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
  VkBufferImageCopy copy = {.bufferOffset = upload->used,
                            .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                            .imageOffset = {(int32_t)x, (int32_t)y, 0},
                            .imageExtent = {width, height, 1}};
  vkCmdCopyBufferToImage(upload->commandBuffer, upload->staging->buf, image->img,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
  barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(upload->commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
  upload->used += size;
  return true;
}

void _vk2dRendererDestroyUploads(void) {
  VK2DRenderer renderer = vk2dRendererGetPointer();
  while (renderer->uploads != NULL) {
    struct VK2DUpload *upload = renderer->uploads;
    renderer->uploads = upload->next;
    if (upload->mapped != NULL) vmaUnmapMemory(renderer->vma, upload->staging->mem);
    vk2dBufferFree(upload->staging);
    if (upload->fence != VK_NULL_HANDLE) vkDestroyFence(renderer->ld->dev, upload->fence, NULL);
    if (upload->commandBuffer != VK_NULL_HANDLE)
      vk2dLogicalDeviceFreeCommandBuffer(renderer->ld, upload->commandBuffer);
    free(upload);
  }
}

void _vk2dRendererCreatePipelineCache(void) {
  VK2DRenderer renderer = vk2dRendererGetPointer();
  const VkPhysicalDeviceProperties *props = &renderer->pd->props;
  char *directory = SDL_GetPrefPath("Vulkan2D", SDL_GetWindowTitle(renderer->window));
  void *data = NULL;
  size_t size = 0;
  if (directory != NULL) {
    size_t length = strlen(directory) + 80;
    renderer->pipelineCachePath = malloc(length);
    if (renderer->pipelineCachePath != NULL) {
      snprintf(renderer->pipelineCachePath, length, "%s%08x-%08x-%08x.cache", directory,
               props->vendorID, props->deviceID, props->driverVersion);
      FILE *file = fopen(renderer->pipelineCachePath, "rb");
      if (file != NULL) {
        if (fseek(file, 0, SEEK_END) == 0) {
          long length = ftell(file);
          if (length >= 32 && length <= 64 * 1024 * 1024 && fseek(file, 0, SEEK_SET) == 0) {
            data = malloc((size_t)length);
            if (data != NULL && fread(data, 1, (size_t)length, file) == (size_t)length) {
              uint32_t header[4];
              memcpy(header, data, sizeof(header));
              if (header[0] >= 32 && header[0] <= (uint32_t)length &&
                  header[1] == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
                  header[2] == props->vendorID && header[3] == props->deviceID &&
                  memcmp((uint8_t *)data + 16, props->pipelineCacheUUID, VK_UUID_SIZE) == 0)
                size = (size_t)length;
            }
          }
        }
        fclose(file);
      }
    }
    SDL_free(directory);
  }
  VkPipelineCacheCreateInfo info = {.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,
                                    .initialDataSize = size,
                                    .pInitialData = size ? data : NULL};
  VkResult result = vkCreatePipelineCache(renderer->ld->dev, &info, NULL, &renderer->pipelineCache);
  if (result != VK_SUCCESS && size != 0) {
    info.initialDataSize = 0;
    info.pInitialData = NULL;
    result = vkCreatePipelineCache(renderer->ld->dev, &info, NULL, &renderer->pipelineCache);
  }
  free(data);
  if (result != VK_SUCCESS) {
    renderer->pipelineCache = VK_NULL_HANDLE;
    vk2dLogWarn("Pipeline cache unavailable, continuing without it (%i).", result);
  }
}

void _vk2dRendererDestroyPipelineCache(void) {
  VK2DRenderer renderer = vk2dRendererGetPointer();
  if (renderer->pipelineCache != VK_NULL_HANDLE) {
    size_t size = 0;
    if (renderer->pipelineCachePath != NULL &&
        vkGetPipelineCacheData(renderer->ld->dev, renderer->pipelineCache, &size, NULL) ==
            VK_SUCCESS) {
      void *data = malloc(size);
      if (data != NULL && vkGetPipelineCacheData(renderer->ld->dev, renderer->pipelineCache, &size,
                                                 data) == VK_SUCCESS) {
        size_t length = strlen(renderer->pipelineCachePath) + 5;
        char *temporary = malloc(length);
        if (temporary != NULL) {
          snprintf(temporary, length, "%s.tmp", renderer->pipelineCachePath);
          FILE *file = fopen(temporary, "wb");
          if (file != NULL) {
            bool written = fwrite(data, 1, size, file) == size;
            if (fclose(file) != 0) written = false;
            if (written) rename(temporary, renderer->pipelineCachePath);
            remove(temporary);
          }
          free(temporary);
        }
      }
      free(data);
    }
    vkDestroyPipelineCache(renderer->ld->dev, renderer->pipelineCache, NULL);
    renderer->pipelineCache = VK_NULL_HANDLE;
  }
  free(renderer->pipelineCachePath);
  renderer->pipelineCachePath = NULL;
}
