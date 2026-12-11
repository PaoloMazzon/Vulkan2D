/// \file Image.c
/// \author Paolo Mazzon
#include "VK2D/Image.h"
#include "VK2D/Buffer.h"
#include "VK2D/Initializers.h"
#include "VK2D/LogicalDevice.h"
#include "VK2D/Opaque.h"
#include "VK2D/PhysicalDevice.h"
#include "VK2D/RendererResources.h"
#include "VK2D/Validation.h"
#define STB_IMAGE_IMPLEMENTATION
#include "VK2D/Renderer.h"
#include "VK2D/stb_image.h"
#include <stdlib.h>

#include <vk_mem_alloc.h>

#if SDL_BYTEORDER == SDL_BIG_ENDIAN
Uint32 rmask = 0xff000000;
Uint32 gmask = 0x00ff0000;
Uint32 bmask = 0x0000ff00;
Uint32 amask = 0x000000ff;
#else
Uint32 rmask = 0x000000ff;
Uint32 gmask = 0x0000ff00;
Uint32 bmask = 0x00ff0000;
Uint32 amask = 0xff000000;
#endif

// Internal functions

void vk2dIImageTransitionImageLayout(VK2DLogicalDevice dev, VkImage image,
                                     VkImageLayout oldLayout,
                                     VkImageLayout newLayout, bool mainThread) {
	VkCommandBuffer buffer = vk2dLogicalDeviceGetSingleUseBuffer(dev);
	if (buffer == VK_NULL_HANDLE)
		return;
	VkPipelineStageFlags sourceStage = 0;
	VkPipelineStageFlags destinationStage = 0;

	VkImageMemoryBarrier barrier = {0};
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.oldLayout = oldLayout;
	barrier.newLayout = newLayout;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.baseMipLevel = 0;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.baseArrayLayer = 0;
	barrier.subresourceRange.layerCount = 1;

	if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
	    newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
		barrier.srcAccessMask = 0;
		barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

		sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
		destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
	} else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
	           newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
		barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

		sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
		destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	} else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
	           newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
		barrier.srcAccessMask = 0;
		barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

		sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
		destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	} else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED &&
	           newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
		barrier.srcAccessMask = 0;
		barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

		sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
		destinationStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
		                   VK_PIPELINE_STAGE_TRANSFER_BIT;
	} else {
		vk2dRaise(VK2D_STATUS_BAD_FORMAT, "Unsupported image transition.");
	}

	vkCmdPipelineBarrier(buffer, sourceStage, destinationStage, 0, 0,
	                     VK_NULL_HANDLE, 0, VK_NULL_HANDLE, 1, &barrier);

	vk2dLogicalDeviceSubmitSingleBuffer(dev, buffer);
}

// End of internal functions

VK2DImage vk2dImageCreate(VK2DLogicalDevice dev, uint32_t width,
                          uint32_t height, VkFormat format,
                          VkImageAspectFlags aspectMask,
                          VkImageUsageFlags usage,
                          VkSampleCountFlagBits samples) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();

	VK2DImage out = malloc(sizeof(struct VK2DImage_t));

	if (out != NULL) {
		out->dev = dev;
		out->width = width;
		out->height = height;
		out->format = format;
		out->usage = usage;
		out->set = VK_NULL_HANDLE;
		VkImageCreateInfo imageCreateInfo =
		    vk2dInitImageCreateInfo(width, height, format, usage, 1, samples);
		VmaAllocationCreateInfo allocationCreateInfo = {0};
		allocationCreateInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;
		VkResult result = vmaCreateImage(gRenderer->vma, &imageCreateInfo,
		                                 &allocationCreateInfo, &out->img,
		                                 &out->mem, VK_NULL_HANDLE);
		if (result == VK_ERROR_OUT_OF_DEVICE_MEMORY) {
			vk2dRaise(
			    VK2D_STATUS_OUT_OF_VRAM,
			    "Failed to create image of size %ix%i, out of video memory.",
			    width, height);
			free(out);
			out = NULL;
		} else if (result != VK_SUCCESS) {
			vk2dRaise(VK2D_STATUS_VULKAN_ERROR,
			          "Failed to create image of size %ix%i, Vulkan error %i.",
			          width, height, result);
			free(out);
			out = NULL;
		} else {
			// Create the image view
			VkImageViewCreateInfo imageViewCreateInfo =
			    vk2dInitImageViewCreateInfo(out->img, format, aspectMask, 1);
			result = vkCreateImageView(dev->dev, &imageViewCreateInfo, NULL,
			                           &out->view);
			if (result != VK_SUCCESS) {
				vk2dRaise(VK2D_STATUS_VULKAN_ERROR,
				          "Failed to create image view for image of size "
				          "%ix%i, Vulkan error %i.",
				          width, height, result);
				vmaDestroyImage(gRenderer->vma, out->img, out->mem);
				free(out);
				out = NULL;
			}
		}
	} else {
		vk2dRaise(VK2D_STATUS_OUT_OF_RAM, "Failed to allocate image struct.");
		out = NULL;
	}

	return out;
}

VK2DImage vk2dImageLoad(VK2DLogicalDevice dev, const char *filename) {
	int width = 0, height = 0, channels;
	unsigned char *pixels =
	    stbi_load(filename, &width, &height, &channels, STBI_rgb_alpha);
	if (pixels == NULL) {
		vk2dRaise(VK2D_STATUS_FILE_NOT_FOUND, "Failed to load image %s.",
		          filename);
		return NULL;
	}
	VK2DImage image = vk2dImageFromPixels(dev, pixels, width, height, true);

	stbi_image_free(pixels);
	return image;
}

VK2DImage vk2dImageFromPixels(VK2DLogicalDevice dev, const void *pixels,
                              int width, int height, bool mainThread) {
	(void)mainThread;
	VK2DRenderer renderer = vk2dRendererGetPointer();
	if (renderer == NULL || vk2dStatusFatal())
		return NULL;

	if (pixels == NULL || width <= 0 || height <= 0 ||
	    (uint32_t)width > renderer->pd->props.limits.maxImageDimension2D ||
	    (uint32_t)height > renderer->pd->props.limits.maxImageDimension2D) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET, "Invalid image dimensions or pixels.");
		return NULL;
	}
	VK2DImage image = vk2dImageCreate(
	    dev, width, height, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_ASPECT_COLOR_BIT,
	    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
	        VK_IMAGE_USAGE_SAMPLED_BIT,
	    VK_SAMPLE_COUNT_1_BIT);

	if (image != NULL &&
	    !vk2dIRendererUploadImage(image, pixels, 0, 0, width, height, true)) {
		vk2dImageFree(image);
		return NULL;
	}
	return image;
}

bool vk2dImageUpdate(VK2DImage img, const void *pixels, int x, int y, int w,
                     int h) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (gRenderer == NULL) {
		vk2dRaise(VK2D_STATUS_RENDERER_NOT_INITIALIZED,
		          "Renderer is not initialized.");
		return false;
	}
	if (img == NULL || pixels == NULL) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET,
		          "Cannot update a NULL image or from NULL pixels.");
		return false;
	}
	if ((img->usage &
	     (VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT)) !=
	        (VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT) ||
	    (img->format != VK_FORMAT_R8G8B8A8_SRGB &&
	     img->format != VK_FORMAT_R8G8B8A8_UNORM)) {
		vk2dRaise(VK2D_STATUS_BAD_ASSET,
		          "Image cannot receive sampled RGBA pixel updates.");
		return false;
	}
	if (w <= 0 || h <= 0 || x < 0 || y < 0 ||
	    (uint64_t)x + (uint64_t)w > img->width ||
	    (uint64_t)y + (uint64_t)h > img->height) {
		vk2dRaise(VK2D_STATUS_BEYOND_LIMIT,
		          "Region (%i, %i, %i, %i) does not fit the %ux%u image.", x, y,
		          w, h, img->width, img->height);
		return false;
	}

	if (vk2dStatusFatal())
		return false;
	return vk2dIRendererUploadImage(img, pixels, x, y, w, h, false);
}

static void destroyImage(void *resource) {
	VK2DImage img = resource;
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (img != NULL) {
		vkDestroyImageView(img->dev->dev, img->view, VK_NULL_HANDLE);
		vmaDestroyImage(gRenderer->vma, img->img, img->mem);
		free(img);
	}
}
void vk2dImageFree(VK2DImage img) { vk2dIRendererRetire(img, destroyImage); }
