/// \file Texture.c
/// \author Paolo Mazzon
#include "VK2D/Texture.h"
#include "VK2D/Buffer.h"
#include "VK2D/DescriptorControl.h"
#include "VK2D/Image.h"
#include "VK2D/Initializers.h"
#include "VK2D/Logger.h"
#include "VK2D/LogicalDevice.h"
#include "VK2D/Opaque.h"
#include "VK2D/Renderer.h"
#include "VK2D/RendererResources.h"
#include "VK2D/Util.h"
#include "VK2D/Validation.h"
#include "VK2D/stb_image.h"
#include <math.h>
#include <stdlib.h>

static bool vk2dITextureAddToTextureArray(VK2DTexture tex) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (tex == NULL || vk2dStatusFatal())
		return false;

	// Find an available slot
	int spot = -1;
	for (int i = 0; i < gRenderer->options.maxTextures; i++) {
		if (!gRenderer->textureArray[i].active) {
			spot = i;
			break;
		}
	}

	if (spot == -1) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET, "Ran out of space for more textures.");
		return false;
	} else {
		SDL_SetAtomicInt(&tex->descriptorIndex, spot);
		gRenderer->textureArray[spot].active = true;

		// Write the descriptor set
		VkDescriptorImageInfo imageInfo = {
		    .imageView = tex->img->view,
		    .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkWriteDescriptorSet write = {
		    .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
		    .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
		    .dstArrayElement = spot,
		    .pImageInfo = &imageInfo,
		    .dstBinding = 2,
		    .dstSet = gRenderer->texArrayDescriptorSet,
		    .descriptorCount = 1,
		};
		vkUpdateDescriptorSets(gRenderer->ld->dev, 1, &write, 0,
		                       VK_NULL_HANDLE);
	}
	return true;
}

VK2DTexture vk2dITextureLoadFromImageInternal(VK2DImage image,
                                              bool mainThread) {
	if (image == NULL || vk2dStatusFatal())
		return NULL;
	VK2DTexture out = calloc(1, sizeof(struct VK2DTexture_t));
	VK2DRenderer renderer = vk2dRendererGetPointer();
	if (renderer == NULL)
		return NULL;

	if (out != NULL) {
		out->img = image;
		// Register here once for all image-loading paths, including file and
		// memory loads.
		if (!vk2dITextureAddToTextureArray(out)) {
			free(out);
			return NULL;
		}
	} else {
		vk2dRaise(VK2D_STATUS_OUT_OF_RAM, "Failed to allocate texture.");
	}

	return out;
}

VK2DTexture vk2dTextureLoadFromImage(VK2DImage image) {
	return vk2dITextureLoadFromImageInternal(image, true);
}

VK2DTexture vk2dITextureFromInternal(const void *data, int size,
                                     bool mainThread) {
	VK2DImage image;
	VK2DTexture out = NULL;

	int x, y, channels;
	void *pixels = stbi_load_from_memory(data, size, &x, &y, &channels, 4);
	if (pixels != NULL) {
		image = vk2dImageFromPixels(vk2dRendererGetDevice(), pixels, x, y,
		                            mainThread);
		if (image != NULL) {
			out = vk2dITextureLoadFromImageInternal(image, mainThread);
			if (out != NULL)
				out->imgHandled = true;
			else
				vk2dImageFree(image);
		}
	} else {
		vk2dRaise(VK2D_STATUS_BAD_FORMAT, "Problem with texture image format.");
	}

	if (pixels != NULL) {
		stbi_image_free(pixels);
	}

	return out;
}

VK2DTexture vk2dTextureFrom(const void *data, int size) {
	VK2DTexture tex = vk2dITextureFromInternal(data, size, true);
	if (tex == NULL)
		vk2dLogError("Failed to load texture from data of size %i.", size);
	return tex;
}

VK2DTexture vk2dTextureLoad(const char *filename) {
	uint32_t size;
	VK2DTexture tex = NULL;
	void *data = vk2dILoadFile(filename, &size);
	if (data != NULL) {
		tex = vk2dITextureFromInternal(data, size, true);
		free(data);
	} else {
	}
	return tex;
}

void vk2dICameraUpdateUBO(VK2DUniformBufferObject *ubo, VK2DCameraSpec *camera,
                          int index);
void vk2dIImageTransitionImageLayout(VK2DLogicalDevice dev, VkImage image,
                                     VkImageLayout oldLayout,
                                     VkImageLayout newLayout, bool mainThread);
void vk2dIRendererAddTarget(VK2DTexture tex);
void vk2dIRendererRemoveTarget(VK2DTexture tex);
VK2DTexture vk2dTextureCreate(float width, float height) {
	VK2DRenderer renderer = vk2dRendererGetPointer();

	if (renderer == NULL || vk2dStatusFatal())
		return NULL;
	if (!isfinite(width) || !isfinite(height) || width < 1 || height < 1 ||
	    width > renderer->pd->props.limits.maxImageDimension2D ||
	    height > renderer->pd->props.limits.maxImageDimension2D) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET, "Invalid render target dimensions.");
		return NULL;
	}
	VK2DTexture texture = calloc(1, sizeof(*texture));

	if (texture == NULL) {
		vk2dRaise(VK2D_STATUS_OUT_OF_RAM, "Failed to allocate render target.");
		return NULL;
	}
	SDL_SetAtomicInt(&texture->descriptorIndex, -1);
	texture->imgHandled = true;
	VK2DLogicalDevice device = renderer->ld;
	VkFormat format = renderer->surfaceFormat.format;
	texture->img = vk2dImageCreate(
	    device, width, height, format, VK_IMAGE_ASPECT_COLOR_BIT,
	    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
	        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
	    VK_SAMPLE_COUNT_1_BIT);
	if (texture->img == NULL)
		goto fail;
	if (renderer->config.msaa > 1) {
		texture->sampledImg = vk2dImageCreate(
		    device, width, height, format, VK_IMAGE_ASPECT_COLOR_BIT,
		    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
		    (VkSampleCountFlagBits)renderer->config.msaa);
		if (texture->sampledImg == NULL)
			goto fail;
		vk2dIImageTransitionImageLayout(
		    device, texture->sampledImg->img, VK_IMAGE_LAYOUT_UNDEFINED,
		    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, true);
	}
	texture->depthBuffer = vk2dImageCreate(
	    device, width, height, renderer->depthBufferFormat,
	    VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
	    (VkSampleCountFlagBits)renderer->config.msaa);
	if (texture->depthBuffer == NULL || vk2dStatusFatal())
		goto fail;
	vk2dIImageTransitionImageLayout(
	    device, texture->img->img, VK_IMAGE_LAYOUT_UNDEFINED,
	    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, true);
	VkImageView views[3] = {texture->img->view, texture->depthBuffer->view,
	                        VK_NULL_HANDLE};
	uint32_t count = 2;
	if (texture->sampledImg != NULL) {
		views[0] = texture->sampledImg->view;
		views[2] = texture->img->view;
		count = 3;
	}

	VkFramebufferCreateInfo info = vk2dInitFramebufferCreateInfo(
	    renderer->externalTargetRenderPass, width, height, views, count);
	if (vkCreateFramebuffer(device->dev, &info, NULL, &texture->fbo) !=
	    VK_SUCCESS) {
		vk2dRaise(VK2D_STATUS_VULKAN_ERROR,
		          "Failed to create render target framebuffer.");
		goto fail;
	}
	VK2DCameraSpec camera = {VK2D_CAMERA_TYPE_DEFAULT,
	                         0,
	                         0,
	                         width,
	                         height,
	                         1,
	                         0,
	                         0,
	                         0,
	                         width,
	                         height};
	VK2DUniformBufferObject ubo = {0};
	vk2dICameraUpdateUBO(&ubo, &camera, 0);
	texture->ubo = vk2dBufferLoad(
	    device, sizeof(ubo), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &ubo, true);
	if (texture->ubo == NULL || vk2dStatusFatal())
		goto fail;
	texture->uboSet =
	    vk2dDescConAcquireBufferSet(renderer->descConVP, texture->ubo);
	if (texture->uboSet == VK_NULL_HANDLE ||
	    !vk2dITextureAddToTextureArray(texture))
		goto fail;
	vk2dIRendererAddTarget(texture);
	return texture;
fail:
	vk2dTextureFree(texture);
	return NULL;
}

bool vk2dTextureUpdate(VK2DTexture tex, const void *pixels) {
	if (tex == NULL || tex->img == NULL) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET, "Cannot update a NULL texture.");
		return false;
	}
	return vk2dTextureUpdateRegion(tex, pixels, 0, 0, (int)tex->img->width,
	                               (int)tex->img->height);
}

bool vk2dTextureUpdateRegion(VK2DTexture tex, const void *pixels, int x, int y,
                             int w, int h) {
	if (tex == NULL || tex->img == NULL) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET, "Cannot update a NULL texture.");
		return false;
	}
	if (vk2dTextureIsTarget(tex)) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET,
		          "Cannot update the pixels of a render target texture.");
		return false;
	}
	return vk2dImageUpdate(tex->img, pixels, x, y, w, h);
}

float vk2dTextureWidth(VK2DTexture tex) { return tex->img->width; }

float vk2dTextureHeight(VK2DTexture tex) { return tex->img->height; }

bool vk2dTextureIsTarget(VK2DTexture tex) { return tex->fbo != VK_NULL_HANDLE; }

VK2DImage vk2dTextureGetImage(VK2DTexture tex) { return tex->img; }

static void destroyTexture(void *resource) {
	VK2DTexture texture = resource;
	VK2DRenderer renderer = vk2dRendererGetPointer();
	if (texture->fbo != VK_NULL_HANDLE)
		vkDestroyFramebuffer(renderer->ld->dev, texture->fbo, NULL);
	if (texture->imgHandled)
		vk2dImageFree(texture->img);
	// Runs once the GPU is done with the target, so its set can be reused
	if (texture->uboSet != VK_NULL_HANDLE)
		vk2dDescConRecycleSet(renderer->descConVP, texture->uboSet);
	vk2dBufferFree(texture->ubo);
	vk2dImageFree(texture->sampledImg);
	vk2dImageFree(texture->depthBuffer);
	int index = SDL_GetAtomicInt(&texture->descriptorIndex);
	if (index >= 0 && (uint32_t)index < renderer->options.maxTextures)
		renderer->textureArray[index].active = false;
	free(texture);
}

void vk2dTextureFree(VK2DTexture tex) {
	if (tex == NULL)
		return;
	VK2DRenderer renderer = vk2dRendererGetPointer();
	if (renderer->target == tex && renderer->procedStartFrame)
		vk2dRendererSetTarget(VK2D_TARGET_SCREEN);
	vk2dIRendererRemoveTarget(tex);
	vk2dIRendererRetire(tex, destroyTexture);
}

uint32_t vk2dTextureGetID(VK2DTexture tex) {
	uint32_t val = SDL_GetAtomicInt(&tex->descriptorIndex);
	return val;
}

bool vk2dTextureCopyPixels(VK2DTexture tex, void *outPixels) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	VK2DLogicalDevice dev = vk2dRendererGetDevice();
	if (gRenderer == NULL || dev == NULL || tex == NULL || tex->img == NULL ||
	    outPixels == NULL)
		return false;

	if (!(tex->img->usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
	    (tex->img->format != VK_FORMAT_R8G8B8A8_SRGB &&
	     tex->img->format != VK_FORMAT_R8G8B8A8_UNORM &&
	     tex->img->format != VK_FORMAT_B8G8R8A8_SRGB &&
	     tex->img->format != VK_FORMAT_B8G8R8A8_UNORM)) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET,
		          "Texture does not support RGBA readback.");
		return false;
	}
	uint32_t w = tex->img->width;
	uint32_t h = tex->img->height;
	VkDeviceSize size = (VkDeviceSize)w * h * 4;

	VK2DBuffer stage =
	    vk2dBufferCreate(dev, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
		                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
	if (stage == NULL)
		return false;

	VkCommandBuffer cb = vk2dLogicalDeviceGetSingleUseBuffer(dev);
	if (cb == VK_NULL_HANDLE) {
		vk2dBufferFree(stage);
		return false;
	}

	VkImageMemoryBarrier barrier = {0};
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = tex->img->img;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.baseMipLevel = 0;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.baseArrayLayer = 0;
	barrier.subresourceRange.layerCount = 1;
	barrier.srcAccessMask =
	    VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

	vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
	                     VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, VK_NULL_HANDLE,
	                     0, VK_NULL_HANDLE, 1, &barrier);

	VkBufferImageCopy region = {0};
	region.bufferOffset = 0;
	region.bufferRowLength = 0;
	region.bufferImageHeight = 0;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.mipLevel = 0;
	region.imageSubresource.baseArrayLayer = 0;
	region.imageSubresource.layerCount = 1;
	region.imageExtent.width = w;
	region.imageExtent.height = h;
	region.imageExtent.depth = 1;

	vkCmdCopyImageToBuffer(cb, tex->img->img,
	                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stage->buf, 1,
	                       &region);

	barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

	vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
	                     VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, 0, 0,
	                     VK_NULL_HANDLE, 0, VK_NULL_HANDLE, 1, &barrier);

	VkMemoryBarrier hostBarrier = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
	                               .srcAccessMask =
	                                   VK_ACCESS_TRANSFER_WRITE_BIT,
	                               .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
	vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT,
	                     VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hostBarrier, 0,
	                     NULL, 0, NULL);
	if (!vk2dILogicalDeviceSubmitSingleBuffer(dev, cb)) {
		vk2dBufferFree(stage);
		return false;
	}

	void *mapped = NULL;
	VkResult res = vmaMapMemory(gRenderer->vma, stage->mem, &mapped);
	if (res == VK_SUCCESS && mapped != NULL) {
		const uint8_t *src = (const uint8_t *)mapped;
		uint8_t *dst = (uint8_t *)outPixels;
		// Render targets are BGRA, loaded textures are already RGBA
		const int red = (tex->img->format == VK_FORMAT_B8G8R8A8_SRGB ||
		                 tex->img->format == VK_FORMAT_B8G8R8A8_UNORM)
		                    ? 2
		                    : 0;
		for (uint32_t i = 0; i < w * h; i++) {
			dst[i * 4 + 0] = src[i * 4 + red];
			dst[i * 4 + 1] = src[i * 4 + 1];
			dst[i * 4 + 2] = src[i * 4 + 2 - red];
			dst[i * 4 + 3] = src[i * 4 + 3];
		}
		vmaUnmapMemory(gRenderer->vma, stage->mem);
	}

	vk2dBufferFree(stage);
	return res == VK_SUCCESS && mapped != NULL;
}
