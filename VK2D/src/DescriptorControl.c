/// \file DescriptorControl.c
/// \author Paolo Mazzon
#include "VK2D/DescriptorControl.h"
#include "VK2D/Constants.h"
#include "VK2D/Initializers.h"
#include "VK2D/Opaque.h"
#include "VK2D/Renderer.h"
#include "VK2D/Validation.h"
#include <stdlib.h>

// Places another descriptor pool at the end of a given desc con's list,
// extending the list if need be
static void vk2dIDescConAppendList(VK2DDescCon descCon) {
	if (vk2dStatusFatal())
		return;
	if (descCon->poolListSize == descCon->poolsInUse) {
		VkDescriptorPool *newList =
		    realloc(descCon->pools,
			        sizeof(VkDescriptorPool) *
			            (descCon->poolListSize + VK2D_DEFAULT_ARRAY_EXTENSION));
		if (newList != NULL) {
			descCon->poolListSize += VK2D_DEFAULT_ARRAY_EXTENSION;
			descCon->pools = newList;
		} else {
			vk2dRaise(VK2D_STATUS_OUT_OF_RAM,
			          "Failed to append descriptor control list.");
			return;
		}
	}

	VkDescriptorPoolSize sizes[3];
	uint32_t i = 0;
	if (descCon->buffer != VK2D_NO_LOCATION) {
		sizes[i].descriptorCount = VK2D_DEFAULT_DESCRIPTOR_POOL_ALLOCATION;
		sizes[i].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		i++;
	}
	if (descCon->sampler != VK2D_NO_LOCATION) {
		sizes[i].descriptorCount = VK2D_DEFAULT_DESCRIPTOR_POOL_ALLOCATION;
		sizes[i].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
		i++;
	}
	if (descCon->storageBuffer != VK2D_NO_LOCATION) {
		sizes[i].descriptorCount = VK2D_DEFAULT_DESCRIPTOR_POOL_ALLOCATION;
		sizes[i].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		if (descCon->layout == vk2dRendererGetPointer()->dslSpriteBatch)
			sizes[i].descriptorCount *= 2;
		i++;
	}
	VkDescriptorPoolCreateInfo createInfo = vk2dInitDescriptorPoolCreateInfo(
	    sizes, i, VK2D_DEFAULT_DESCRIPTOR_POOL_ALLOCATION);
	if (descCon->updateAfterBind)
		createInfo.flags |= VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
	VkResult result =
	    vkCreateDescriptorPool(descCon->dev->dev, &createInfo, VK_NULL_HANDLE,
		                       &descCon->pools[descCon->poolsInUse]);
	if (result != VK_SUCCESS) {
		vk2dRaise(VK2D_STATUS_VULKAN_ERROR,
		          "Failed to create descriptor pool, Vulkan error %i.", result);
	}
	if (result == VK_SUCCESS)
		descCon->poolsInUse++;
}

// Allocates a new set from the controller's pools without caching it
static VkDescriptorSet vk2dIDescConAllocateSet(VK2DDescCon descCon) {
	VkDescriptorSet set = VK_NULL_HANDLE;
	uint32_t i = descCon->allocationPool;
	VkResult res;
	VkDescriptorSetAllocateInfo allocInfo =
	    vk2dInitDescriptorSetAllocateInfo(VK_NULL_HANDLE, 1, &descCon->layout);

	if (descCon->pools == NULL)
		vk2dIDescConAppendList(descCon);

	while (set == VK_NULL_HANDLE && !vk2dStatusFatal()) {
		allocInfo.descriptorPool = descCon->pools[i];
		res = vkAllocateDescriptorSets(descCon->dev->dev, &allocInfo, &set);
		if (res == VK_ERROR_OUT_OF_POOL_MEMORY ||
		    res == VK_ERROR_FRAGMENTED_POOL) {
			set = VK_NULL_HANDLE;
		} else if (res != VK_SUCCESS) {
			vk2dRaise(VK2D_STATUS_VULKAN_ERROR,
			          "Failed to create descriptor set, Vulkan error %i.", res);
			break;
		}
		i++;
		if (i == descCon->poolsInUse && set == VK_NULL_HANDLE)
			vk2dIDescConAppendList(descCon);
	}

	if (set != VK_NULL_HANDLE) {
		descCon->allocationPool = i - 1;
		vk2dRendererGetPointer()->stats.descriptorAllocations++;
	}

	return set;
}

// Gets the first available descriptor set from a descriptor controller
// (allocating a new pool if need be)
VkDescriptorSet vk2dIDescConGetAvailableSet(VK2DDescCon descCon) {
	if (vk2dStatusFatal())
		return VK_NULL_HANDLE;

	if (descCon->nextSet < descCon->setCount)
		return descCon->sets[descCon->nextSet++];
	if (descCon->setCount == descCon->setCapacity) {
		uint32_t capacity =
		    descCon->setCapacity ? descCon->setCapacity * 2 : 32;
		VkDescriptorSet *sets =
		    realloc(descCon->sets, capacity * sizeof(*sets));
		if (sets == NULL) {
			vk2dRaise(VK2D_STATUS_OUT_OF_RAM,
			          "Failed to grow descriptor set cache.");
			return VK_NULL_HANDLE;
		}
		descCon->sets = sets;
		descCon->setCapacity = capacity;
	}
	VkDescriptorSet set = vk2dIDescConAllocateSet(descCon);
	if (set != VK_NULL_HANDLE) {
		descCon->sets[descCon->setCount++] = set;
		descCon->nextSet++;
	}

	return set;
}

VK2DDescCon vk2dDescConCreate(VK2DLogicalDevice dev,
                              VkDescriptorSetLayout layout, uint32_t buffer,
                              uint32_t sampler, uint32_t storageBuffer) {
	if (vk2dStatusFatal())
		return NULL;

	VK2DDescCon out = calloc(1, sizeof(struct VK2DDescCon_t));

	if (out != NULL) {
		out->layout = layout;
		out->buffer = buffer;
		out->storageBuffer = storageBuffer;
		out->sampler = sampler;
		out->dev = dev;
		out->pools = NULL;
		out->poolListSize = 0;
		out->poolsInUse = 0;
		out->updateAfterBind = false;
	} else {
		vk2dRaise(VK2D_STATUS_OUT_OF_RAM,
		          "Failed to allocate descriptor controller.");
	}

	return out;
}

void vk2dDescConUpdateAfterBind(VK2DDescCon descCon) {
	descCon->updateAfterBind = true;
}

void vk2dDescConFree(VK2DDescCon descCon) {
	if (descCon != NULL) {
		uint32_t i;
		for (i = 0; i < descCon->poolsInUse; i++)
			vkDestroyDescriptorPool(descCon->dev->dev, descCon->pools[i],
			                        VK_NULL_HANDLE);
		free(descCon->sets);
		free(descCon->freeSets);
		free(descCon->pools);
		free(descCon);
	}
}

static void vk2dIDescConWriteBuffer(VK2DDescCon descCon, VkDescriptorSet set,
                                    VK2DBuffer buffer) {
	VkDescriptorBufferInfo bufferInfo = {0};
	bufferInfo.buffer = buffer->buf;
	bufferInfo.offset = 0;
	bufferInfo.range = buffer->size;
	VkWriteDescriptorSet write = vk2dInitWriteDescriptorSet(
	    VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, descCon->buffer, set, &bufferInfo, 1,
	    VK_NULL_HANDLE);
	vkUpdateDescriptorSets(descCon->dev->dev, 1, &write, 0, VK_NULL_HANDLE);
}

VkDescriptorSet vk2dDescConGetBufferSet(VK2DDescCon descCon,
                                        VK2DBuffer buffer) {
	if (vk2dStatusFatal())
		return VK_NULL_HANDLE;

	VkDescriptorSet set = vk2dIDescConGetAvailableSet(descCon);
	if (set == VK_NULL_HANDLE)
		return VK_NULL_HANDLE;
	vk2dIDescConWriteBuffer(descCon, set, buffer);
	return set;
}

VkDescriptorSet vk2dDescConAcquireBufferSet(VK2DDescCon descCon,
                                            VK2DBuffer buffer) {
	if (vk2dStatusFatal())
		return VK_NULL_HANDLE;

	VkDescriptorSet set = VK_NULL_HANDLE;
	if (descCon->freeSetCount > 0)
		set = descCon->freeSets[--descCon->freeSetCount];
	else
		set = vk2dIDescConAllocateSet(descCon);
	if (set == VK_NULL_HANDLE)
		return VK_NULL_HANDLE;
	vk2dIDescConWriteBuffer(descCon, set, buffer);
	return set;
}

void vk2dDescConRecycleSet(VK2DDescCon descCon, VkDescriptorSet set) {
	if (descCon == NULL || set == VK_NULL_HANDLE)
		return;
	if (descCon->freeSetCount == descCon->freeSetCapacity) {
		uint32_t capacity =
		    descCon->freeSetCapacity ? descCon->freeSetCapacity * 2 : 16;
		VkDescriptorSet *list =
		    realloc(descCon->freeSets, capacity * sizeof(*list));
		if (list == NULL) {
			vk2dRaise(VK2D_STATUS_OUT_OF_RAM,
			          "Failed to grow descriptor set free list.");
			return;
		}
		descCon->freeSets = list;
		descCon->freeSetCapacity = capacity;
	}
	descCon->freeSets[descCon->freeSetCount++] = set;
}

VkDescriptorSet vk2dDescConGetSet(VK2DDescCon descCon) {
	if (vk2dStatusFatal())
		return VK_NULL_HANDLE;

	return vk2dIDescConGetAvailableSet(descCon);
}

VkDescriptorSet vk2dDescConGetSamplerSet(VK2DDescCon descCon, VK2DTexture tex) {
	if (vk2dStatusFatal())
		return VK_NULL_HANDLE;

	VkDescriptorSet set = vk2dIDescConGetAvailableSet(descCon);
	if (set == VK_NULL_HANDLE)
		return VK_NULL_HANDLE;
	VkDescriptorImageInfo imageInfo = {0};
	imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	imageInfo.imageView = tex->img->view;
	VkWriteDescriptorSet write = vk2dInitWriteDescriptorSet(
	    VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, descCon->sampler, set, VK_NULL_HANDLE,
	    1, &imageInfo);
	vkUpdateDescriptorSets(descCon->dev->dev, 1, &write, 0, VK_NULL_HANDLE);
	return set;
}

VkDescriptorSet vk2dDescConGetSamplerBufferSet(VK2DDescCon descCon,
                                               VK2DTexture tex,
                                               VK2DBuffer buffer) {
	if (vk2dStatusFatal())
		return VK_NULL_HANDLE;

	VkDescriptorSet set = vk2dIDescConGetAvailableSet(descCon);
	if (set == VK_NULL_HANDLE)
		return VK_NULL_HANDLE;
	VkWriteDescriptorSet write[2];
	VkDescriptorImageInfo imageInfo = {0};
	imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	imageInfo.imageView = tex->img->view;
	write[1] = vk2dInitWriteDescriptorSet(VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
	                                      descCon->sampler, set, VK_NULL_HANDLE,
	                                      1, &imageInfo);
	VkDescriptorBufferInfo bufferInfo = {0};
	bufferInfo.buffer = buffer->buf;
	bufferInfo.offset = 0;
	bufferInfo.range = buffer->size;
	write[0] = vk2dInitWriteDescriptorSet(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
	                                      descCon->buffer, set, &bufferInfo, 1,
	                                      VK_NULL_HANDLE);
	vkUpdateDescriptorSets(descCon->dev->dev, 2, write, 0, VK_NULL_HANDLE);
	return set;
}

void vk2dDescConReset(VK2DDescCon descCon) {
	if (vk2dStatusFatal())
		return;

	descCon->nextSet = 0;
}
