/// Per-frame upload pages and GPU-only compute output pages.
#include "VK2D/DescriptorBuffer.h"
#include "VK2D/Buffer.h"
#include "VK2D/Opaque.h"
#include "VK2D/Renderer.h"
#include "VK2D/Validation.h"
#include <stdlib.h>
#include <string.h>

static _VK2DDescriptorBufferInternal *appendPage(VK2DDescriptorBuffer db,
                                                 bool deviceOnly) {
	VK2DRenderer renderer = vk2dRendererGetPointer();
	if (db->bufferCount == db->bufferListSize) {
		int capacity = db->bufferListSize + VK2D_DEFAULT_ARRAY_EXTENSION;
		_VK2DDescriptorBufferInternal *pages =
		    realloc(db->buffers, capacity * sizeof(*pages));
		if (pages == NULL) {
			vk2dRaise(VK2D_STATUS_OUT_OF_RAM,
			          "Failed to grow descriptor pages.");
			return NULL;
		}
		db->buffers = pages;
		VkBufferMemoryBarrier *barriers =
		    realloc(db->memoryBarriers, capacity * sizeof(*barriers));
		if (barriers == NULL) {
			vk2dRaise(VK2D_STATUS_OUT_OF_RAM,
			          "Failed to grow descriptor barriers.");
			return NULL;
		}
		db->memoryBarriers = barriers;
		db->bufferListSize = capacity;
	}
	_VK2DDescriptorBufferInternal *page = &db->buffers[db->bufferCount];
	memset(page, 0, sizeof(*page));
	page->deviceOnly = deviceOnly;
	page->deviceBuffer = vk2dBufferCreate(
	    db->dev, db->pageSize,
	    VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
	        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
	        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
	    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
	if (!deviceOnly && page->deviceBuffer != NULL) {
		page->stageBuffer = vk2dBufferCreate(
		    db->dev, db->pageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
		if (page->stageBuffer != NULL &&
		    vmaMapMemory(renderer->vma, page->stageBuffer->mem,
		                 &page->hostData) != VK_SUCCESS)
			vk2dRaise(VK2D_STATUS_VULKAN_ERROR,
			          "Failed to map descriptor staging page.");
	}
	if (page->deviceBuffer == NULL || (!deviceOnly && page->hostData == NULL)) {
		vk2dBufferFree(page->deviceBuffer);
		vk2dBufferFree(page->stageBuffer);
		return NULL;
	}
	db->bufferCount++;
	return page;
}

VK2DDescriptorBuffer vk2dDescriptorBufferCreate(VkDeviceSize pageSize) {
	if (vk2dStatusFatal() || vk2dRendererGetPointer() == NULL)
		return NULL;
	VK2DDescriptorBuffer db = calloc(1, sizeof(*db));
	if (db == NULL) {
		vk2dRaise(VK2D_STATUS_OUT_OF_RAM,
		          "Failed to allocate descriptor buffer.");
		return NULL;
	}
	db->dev = vk2dRendererGetDevice();
	db->pageSize = pageSize;
	return db;
}

void vk2dDescriptorBufferFree(VK2DDescriptorBuffer db) {
	if (db == NULL)
		return;
	for (int i = 0; i < db->bufferCount; i++) {
		if (db->buffers[i].hostData != NULL)
			vmaUnmapMemory(vk2dRendererGetPointer()->vma,
			               db->buffers[i].stageBuffer->mem);
		vk2dBufferFree(db->buffers[i].deviceBuffer);
		vk2dBufferFree(db->buffers[i].stageBuffer);
	}
	free(db->buffers);
	free(db->memoryBarriers);
	free(db);
}

void vk2dDescriptorBufferBeginFrame(VK2DDescriptorBuffer db,
                                    VkCommandBuffer commandBuffer) {
	if (vk2dStatusFatal())
		return;
	db->copyCommandBuffer = commandBuffer;
	for (int i = 0; i < db->bufferCount; i++)
		db->buffers[i].size = 0;
}

static _VK2DDescriptorBufferInternal *
reserve(VK2DDescriptorBuffer db, VkDeviceSize size, bool deviceOnly,
        VkBuffer *outBuffer, VkDeviceSize *offset) {
	*outBuffer = VK_NULL_HANDLE;
	*offset = 0;
	if (vk2dStatusFatal())
		return NULL;
	if (size == 0 || size > db->pageSize) {
		vk2dRaise(VK2D_STATUS_BEYOND_LIMIT,
		          "Descriptor allocation does not fit its page.");
		return NULL;
	}
	_VK2DDescriptorBufferInternal *page = NULL;
	for (int i = 0; i < db->bufferCount; i++) {
		if (db->buffers[i].deviceOnly == deviceOnly &&
		    size <= db->pageSize - db->buffers[i].size) {
			page = &db->buffers[i];
			break;
		}
	}
	if (page == NULL)
		page = appendPage(db, deviceOnly);
	if (page == NULL)
		return NULL;
	*outBuffer = page->deviceBuffer->buf;
	*offset = page->size;
	const VkPhysicalDeviceLimits *limits =
	    &vk2dRendererGetPointer()->pd->props.limits;
	VkDeviceSize alignment = limits->minStorageBufferOffsetAlignment;
	if (alignment < limits->minUniformBufferOffsetAlignment)
		alignment = limits->minUniformBufferOffsetAlignment;
	page->size += size;
	VkDeviceSize padding = (alignment - page->size % alignment) % alignment;
	page->size += padding < db->pageSize - page->size
	                  ? padding
					  : db->pageSize - page->size;
	return page;
}

void vk2dDescriptorBufferCopyData(VK2DDescriptorBuffer db, void *data,
                                  VkDeviceSize size, VkBuffer *outBuffer,
                                  VkDeviceSize *offset) {
	_VK2DDescriptorBufferInternal *page =
	    reserve(db, size, false, outBuffer, offset);
	if (page != NULL)
		memcpy((uint8_t *)page->hostData + *offset, data, size);
}

void vk2dDescriptorBufferReserveSpace(VK2DDescriptorBuffer db,
                                      VkDeviceSize size, VkBuffer *outBuffer,
                                      VkDeviceSize *offset) {
	reserve(db, size, true, outBuffer, offset);
}

void vk2dDescriptorBufferEndFrame(VK2DDescriptorBuffer db,
                                  VkCommandBuffer commandBuffer) {
	VK2DRenderer renderer = vk2dRendererGetPointer();
	if (vk2dStatusFatal())
		return;
	for (int i = 0; i < db->bufferCount; i++) {
		_VK2DDescriptorBufferInternal *page = &db->buffers[i];
		if (page->deviceOnly || page->size == 0)
			continue;
		if (vmaFlushAllocation(renderer->vma, page->stageBuffer->mem, 0,
		                       page->size) != VK_SUCCESS) {
			vk2dRaise(VK2D_STATUS_VULKAN_ERROR,
			          "Failed to flush descriptor staging page.");
			return;
		}
		VkBufferCopy copy = {.size = page->size};
		vkCmdCopyBuffer(commandBuffer, page->stageBuffer->buf,
		                page->deviceBuffer->buf, 1, &copy);
		renderer->stats.descriptorBytes += page->size;
	}
}

static void recordBarrier(VK2DDescriptorBuffer db,
                          VkCommandBuffer commandBuffer, bool compute) {
	if (vk2dStatusFatal())
		return;
	int count = 0;
	for (int i = 0; i < db->bufferCount; i++) {
		_VK2DDescriptorBufferInternal *page = &db->buffers[i];
		if (page->size == 0 || (!compute && page->deviceOnly))
			continue;
		db->memoryBarriers[count++] = (VkBufferMemoryBarrier){
		    .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
		    .srcAccessMask = compute ? VK_ACCESS_SHADER_WRITE_BIT
			                         : VK_ACCESS_TRANSFER_WRITE_BIT,
		    .dstAccessMask = compute ? VK_ACCESS_SHADER_READ_BIT |
			                               VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT
			                         : VK_ACCESS_SHADER_READ_BIT |
			                               VK_ACCESS_UNIFORM_READ_BIT |
			                               VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,
		    .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		    .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		    .buffer = page->deviceBuffer->buf,
		    .size = page->size};
	}
	if (count != 0)
		vkCmdPipelineBarrier(commandBuffer,
		                     compute ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
		                             : VK_PIPELINE_STAGE_TRANSFER_BIT,
		                     compute
		                         ? VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
		                               VK_PIPELINE_STAGE_VERTEX_INPUT_BIT
								 : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
								       VK_PIPELINE_STAGE_VERTEX_INPUT_BIT |
								       VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
								       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		                     0, 0, NULL, count, db->memoryBarriers, 0, NULL);
}

void vk2dDescriptorBufferRecordCopyPipelineBarrier(VK2DDescriptorBuffer db,
                                                   VkCommandBuffer buf) {
	recordBarrier(db, buf, false);
}

void vk2dDescriptorBufferRecordComputePipelineBarrier(VK2DDescriptorBuffer db,
                                                      VkCommandBuffer buf) {
	recordBarrier(db, buf, true);
}
