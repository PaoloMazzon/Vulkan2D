/// \file Camera.c
/// \author Paolo Mazzon
#include "VK2D/Camera.h"
#include "VK2D/Buffer.h"
#include "VK2D/DescriptorControl.h"
#include "VK2D/Opaque.h"
#include "VK2D/Renderer.h"
#include "VK2D/Validation.h"

void vk2dICameraUpdateUBO(VK2DUniformBufferObject *ubo, VK2DCameraSpec *camera);
void vk2dIRendererFlushUBOBuffer(uint32_t frame, int camera);
bool vk2dICameraIndexValid(VK2DCameraIndex index) {
	if (index >= 0 && index < VK2D_MAX_CAMERAS)
		return true;
	vk2dRaise(VK2D_STATUS_BEYOND_LIMIT, "Invalid camera index %i.", index);
	return false;
}

VK2DCameraIndex vk2dCameraCreate(VK2DCameraSpec spec) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (gRenderer == NULL) {
		return VK2D_INVALID_CAMERA;
	}

	VK2DCameraIndex position = VK2D_INVALID_CAMERA;
	// Find a spot for a new camera
	for (int i = 0; i < VK2D_MAX_CAMERAS && position == VK2D_INVALID_CAMERA;
	     i++)
		if (gRenderer->cameras[i].state == VK2D_CAMERA_STATE_DELETED)
			position = i;

	// Create the new camera
	if (position != VK2D_INVALID_CAMERA) {
		// Setup pointer and basic info
		VK2DCamera *cam = &gRenderer->cameras[position];
		vk2dCameraUpdate(position, spec);

		// Create the lists first
		cam->state = VK2D_CAMERA_STATE_NORMAL;
	} else {
		vk2dRaise(VK2D_STATUS_TOO_MANY_CAMERAS, "No more cameras available.");
	}

	return position;
}

void vk2dCameraUpdate(VK2DCameraIndex index, VK2DCameraSpec spec) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (gRenderer == NULL || !vk2dICameraIndexValid(index)) {
		return;
	}

	// Make sure the w/h on screen is not zero
	gRenderer->cameras[index].spec = spec;
	if (gRenderer->cameras[index].spec.wOnScreen == 0)
		gRenderer->cameras[index].spec.wOnScreen = gRenderer->surfaceWidth;
	if (gRenderer->cameras[index].spec.hOnScreen == 0)
		gRenderer->cameras[index].spec.hOnScreen = gRenderer->surfaceHeight;
}

VK2DCameraSpec vk2dCameraGetSpec(VK2DCameraIndex index) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (gRenderer == NULL || !vk2dICameraIndexValid(index)) {
		VK2DCameraSpec s = {0};
		return s;
	}

	return gRenderer->cameras[index].spec;
}

void vk2dCameraSetState(VK2DCameraIndex index, VK2DCameraState state) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (gRenderer == NULL || !vk2dICameraIndexValid(index)) {
		return;
	}

	// Don't allow users to delete the default camera
	if (index == VK2D_DEFAULT_CAMERA && state == VK2D_CAMERA_STATE_DELETED)
		return;

	vk2dRendererFlushSpriteBatch();
	gRenderer->cameras[index].state = state;
}

VK2DCameraState vk2dCameraGetState(VK2DCameraIndex index) {
	VK2DRenderer gRenderer = vk2dRendererGetPointer();
	if (gRenderer == NULL || !vk2dICameraIndexValid(index)) {
		return VK2D_CAMERA_STATE_DELETED;
	}

	return gRenderer->cameras[index].state;
}
