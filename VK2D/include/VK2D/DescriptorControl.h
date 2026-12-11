/// \file DescriptorControl.h
/// \author Paolo Mazzon
/// \brief Makes dynamic descriptor control simpler
#pragma once
#include "VK2D/Structs.h"

#ifdef __cplusplus
extern "C" {
#endif

/// \brief Creates an empty descriptor controller
/// \param layout Descriptor set layout to use
/// \param buffer Location of the buffer or VK2D_NO_LOCATION if unused (binding)
/// \param sampler Location of the sampler or VK2D_NO_LOCATION if unused
/// (binding)
/// \return New descriptor controller or NULL if it failed
VK2DDescCon vk2dDescConCreate(VK2DLogicalDevice dev,
                              VkDescriptorSetLayout layout, uint32_t buffer,
                              uint32_t sampler, uint32_t storageBuffer);

/// \brief Tells the desc con to allocate pools with update after bind
/// \param descCon Desc con to enable this one
/// \warning Make sure the DSL for this desc con had update after bind specified
void vk2dDescConUpdateAfterBind(VK2DDescCon descCon);

/// \brief Frees a descriptor controller from memory
/// \param descCon Descriptor controller to free
void vk2dDescConFree(VK2DDescCon descCon);

/// \brief Creates, updates, and returns a descriptor set ready to be bound to a
/// command buffer
/// \param descCon Descriptor controller to pull the set from
/// \param buffer Buffer to bind to the descriptor set
/// \return Returns a new descriptor set ready to be bound to a command buffer
/// (valid until vk2dDescConReset is called)
VkDescriptorSet vk2dDescConGetBufferSet(VK2DDescCon descCon, VK2DBuffer buffer);

/// \brief Creates, updates, and returns a blank descriptor set
/// \param descCon Descriptor controller to pull the set from
/// \return Returns a new descriptor set
VkDescriptorSet vk2dDescConGetSet(VK2DDescCon descCon);

/// \brief Returns a descriptor set bound to a buffer that the caller owns until
/// it hands it back with vk2dDescConRecycleSet. Unlike vk2dDescConGetBufferSet
/// the set survives vk2dDescConReset.
/// \param descCon Descriptor controller to pull the set from
/// \param buffer Buffer to bind to the descriptor set
/// \return Returns a descriptor set, or VK_NULL_HANDLE on failure
VkDescriptorSet vk2dDescConAcquireBufferSet(VK2DDescCon descCon,
                                            VK2DBuffer buffer);

/// \brief Gives a set from vk2dDescConAcquireBufferSet back for reuse. Only
/// call once the GPU can no longer be reading the set.
/// \param descCon Descriptor controller the set came from
/// \param set Set to recycle
void vk2dDescConRecycleSet(VK2DDescCon descCon, VkDescriptorSet set);

/// \brief Creates, updates, and returns a descriptor set ready to be bound to a
/// command buffer
/// \param descCon Descriptor controller to pull the set from
/// \param tex Texture to bind to the descriptor set (namely the sampler and
/// image view)
/// \return Returns a new descriptor set ready to be bound to a command buffer
/// (valid until vk2dDescConReset is called)
VkDescriptorSet vk2dDescConGetSamplerSet(VK2DDescCon descCon, VK2DTexture tex);

/// \brief Creates, updates, and returns a descriptor set ready to be bound to a
/// command buffer
/// \param descCon Descriptor controller to pull the set from
/// \param tex Texture to bind to the descriptor set
/// \param buffer Buffer to bind to the descriptor set
/// \return Returns a new descriptor set ready to be bound to a command buffer
/// (valid until vk2dDescConReset is called)
VkDescriptorSet vk2dDescConGetSamplerBufferSet(VK2DDescCon descCon,
                                               VK2DTexture tex,
                                               VK2DBuffer buffer);

/// \brief Resets all pools in a descriptor controller (basically deletes all
/// active sets so new ones can be allocated)
/// \param descCon Descriptor controller to reset
void vk2dDescConReset(VK2DDescCon descCon);

#ifdef __cplusplus
}
#endif