/// \file DescriptorBuffer.h
/// \author Paolo Mazzon
/// \brief Tool to automate memory for uniform buffers and such
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "VK2D/Structs.h"

/// \brief Creates an empty descriptor buffer of default size
/// \param vramPageSize Size of each page for this descriptor buffer
/// \return Returns a new descriptor buffer or NULL if it fails
VK2DDescriptorBuffer vk2dDescriptorBufferCreate(VkDeviceSize vramPageSize);

/// \brief Frees a descriptor buffer from memory
/// \param db Descriptor buffer to free
void vk2dDescriptorBufferFree(VK2DDescriptorBuffer db);

/// \brief Prepares the buffer for copying
/// \param db Descriptor buffer to prepare
/// \param copyCommandBuffer Command buffer that will be used for drawing, in
/// recording state
void vk2dDescriptorBufferBeginFrame(VK2DDescriptorBuffer db,
                                    VkCommandBuffer copyCommandBuffer);

/// \brief Adds data to the buffer, resizing itself if it needs to
/// \param db Descriptor buffer to add data to
/// \param data Pointer to the data to add
/// \param size Size in bytes of the data
/// \param outBuffer Will be filled with the pointer to the internal Vulkan
/// buffer that the memory is located in
/// \param offset Location in outBuffer where the copied data is
/// \warning size must be positive and no larger than the page size
void vk2dDescriptorBufferCopyData(VK2DDescriptorBuffer db, void *data,
                                  VkDeviceSize size, VkBuffer *outBuffer,
                                  VkDeviceSize *offset);

/// \brief Reserves a given amount of space in the descriptor buffer and returns
/// a buffer and offset where that size is available (mainly for compute
/// shaders)
/// \param db Descriptor buffer to pull from
/// \param size Size to reserve in the db
/// \param outBuffer Will be filled with the corresponding Vulkan buffer where
/// the space is reserved
/// \param offset Offset in the buffer where its available
/// \warning size must be positive and no larger than the configured page size;
/// output uses GPU-only pages
void vk2dDescriptorBufferReserveSpace(VK2DDescriptorBuffer db,
                                      VkDeviceSize size, VkBuffer *outBuffer,
                                      VkDeviceSize *offset);

/// \brief Finishes tasks that need to be done in command buffers before the
/// queue is submitted
/// \param db Descriptor buffer to finish the frame on
/// \param commandBuffer A (likely new) command buffer in recording state that
/// will have the memory copy placed into it
void vk2dDescriptorBufferEndFrame(VK2DDescriptorBuffer db,
                                  VkCommandBuffer commandBuffer);

/// \brief Records a pipeline barrier to block compute until copy is done
/// \param db Descriptor buffer to get the memory barriers from
/// \param buf Buffer to record to
void vk2dDescriptorBufferRecordCopyPipelineBarrier(VK2DDescriptorBuffer db,
                                                   VkCommandBuffer buf);

/// \brief Records a pipeline barrier to block vertex input until compute is
/// done
/// \param db Descriptor buffer to get the memory barriers from
/// \param buf Buffer to record to
void vk2dDescriptorBufferRecordComputePipelineBarrier(VK2DDescriptorBuffer db,
                                                      VkCommandBuffer buf);

#ifdef __cplusplus
}
#endif