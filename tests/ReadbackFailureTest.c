#undef NDEBUG
#include "VK2D/Image.h"
#include "VK2D/VK2D.h"
#include "VK2D/Validation.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <string.h>

static int mode, armed, injected, ended, submitted, waited;
bool __real_vk2dIRendererFlushUploads(void);
bool __wrap_vk2dIRendererFlushUploads(void) {
  if (armed && mode == 6) {
    armed = 0; injected = 1;
    vk2dRaise(VK2D_STATUS_VULKAN_ERROR, "Injected upload flush failure.");
    return false;
  }
  return __real_vk2dIRendererFlushUploads();
}
VkResult __real_vkAllocateCommandBuffers(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
VkResult __wrap_vkAllocateCommandBuffers(VkDevice d, const VkCommandBufferAllocateInfo *i, VkCommandBuffer *b) {
  if (armed && mode == 1) { armed = 0; injected = 1; return VK_ERROR_OUT_OF_HOST_MEMORY; }
  return __real_vkAllocateCommandBuffers(d, i, b);
}
VkResult __real_vkBeginCommandBuffer(VkCommandBuffer, const VkCommandBufferBeginInfo *);
VkResult __wrap_vkBeginCommandBuffer(VkCommandBuffer b, const VkCommandBufferBeginInfo *i) {
  if (armed && mode == 2) { armed = 0; injected = 1; return VK_ERROR_OUT_OF_HOST_MEMORY; }
  return __real_vkBeginCommandBuffer(b, i);
}
VkResult __real_vkEndCommandBuffer(VkCommandBuffer);
VkResult __wrap_vkEndCommandBuffer(VkCommandBuffer b) {
  if (armed && mode == 3) { armed = 0; injected = 1; return VK_ERROR_OUT_OF_HOST_MEMORY; }
  if (armed || injected) ended++;
  return __real_vkEndCommandBuffer(b);
}
VkResult __real_vkQueueSubmit(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
VkResult __wrap_vkQueueSubmit(VkQueue q, uint32_t n, const VkSubmitInfo *i, VkFence f) {
  if (armed && mode == 4) { armed = 0; injected = 1; return VK_ERROR_OUT_OF_HOST_MEMORY; }
  if (armed || injected) submitted++;
  return __real_vkQueueSubmit(q, n, i, f);
}
VkResult __real_vkQueueWaitIdle(VkQueue);
VkResult __wrap_vkQueueWaitIdle(VkQueue q) {
  VkResult r = __real_vkQueueWaitIdle(q);
  if (armed && mode == 5 && r == VK_SUCCESS) { armed = 0; injected = 1; return VK_ERROR_OUT_OF_HOST_MEMORY; }
  if (armed || injected) waited++;
  return r;
}
int main(int argc, char **argv) {
  assert(argc == 2);
  mode = argv[1][0] - '0';
  assert(SDL_Init(SDL_INIT_VIDEO));
  SDL_Window *window = SDL_CreateWindow("Readback failure test", 64, 64, SDL_WINDOW_VULKAN);
  assert(window);
  VK2DStartupOptions options = {.enableDebug = true, .quitOnError = false, .maxTextures = 4};
  VK2DRendererConfig config = {VK2D_MSAA_1X, VK2D_SCREEN_MODE_VSYNC, VK2D_FILTER_TYPE_NEAREST};
  assert(vk2dRendererInit(window, config, &options) == VK2D_SUCCESS);
  if (strstr(vk2dRendererGetDeviceProperties()->deviceName, "Mock")) {
    vk2dRendererQuit(), SDL_DestroyWindow(window), SDL_Quit();
    return 77;
  }
  unsigned char pixels[16] = {255, 0, 0, 255};
  unsigned char output[16], expected[16];
  memset(output, 0xa5, sizeof output), memset(expected, 0xa5, sizeof expected);
  VK2DImage image = vk2dImageFromPixels(vk2dRendererGetDevice(), pixels, 2, 2, true);
  VK2DTexture texture = vk2dTextureLoadFromImage(image);
  assert(texture);
  vk2dRendererWait();
  armed = 1;
  assert(!vk2dTextureCopyPixels(texture, output));
  assert(injected && !memcmp(output, expected, sizeof output));
  if (mode <= 2) assert(ended == 0 && submitted == 0 && waited == 0);
  if (mode == 3 || mode == 6) assert(submitted == 0 && waited == 0);
  if (mode == 4) assert(waited == 0);
  vk2dTextureFree(texture), vk2dImageFree(image);
  vk2dRendererQuit(), SDL_DestroyWindow(window), SDL_Quit();
}
