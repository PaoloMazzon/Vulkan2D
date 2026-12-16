#undef NDEBUG
#include "VK2D/Validation.h"
#include "VK2D/Opaque.h"
#include "VK2D/VK2D.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <string.h>

static int mode, armed, imageWait, injected, resets, submissions, presents;
static VkFence priorImageFence;
VkResult __real_vkAcquireNextImageKHR(VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t *);
VkResult __wrap_vkAcquireNextImageKHR(VkDevice d, VkSwapchainKHR s, uint64_t t, VkSemaphore sem, VkFence f, uint32_t *i) {
  VkResult r = __real_vkAcquireNextImageKHR(d, s, t, sem, f, i);
  if (armed && (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR)) {
    priorImageFence = vk2dRendererGetPointer()->imagesInFlight[*i];
    imageWait = priorImageFence != VK_NULL_HANDLE;
  }
  return r;
}
VkResult __real_vkWaitForFences(VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t);
VkResult __wrap_vkWaitForFences(VkDevice d, uint32_t n, const VkFence *f, VkBool32 all, uint64_t t) {
  VkResult r = __real_vkWaitForFences(d, n, f, all, t);
  if (armed && mode == 1 && imageWait && r == VK_SUCCESS) {
    armed = 0, injected = 1;
    return VK_ERROR_OUT_OF_HOST_MEMORY;
  }
  return r;
}
VkResult __real_vkResetCommandBuffer(VkCommandBuffer, VkCommandBufferResetFlags);
VkResult __wrap_vkResetCommandBuffer(VkCommandBuffer b, VkCommandBufferResetFlags f) {
  if (injected) resets++;
  if (armed && mode == 2) {
    armed = 0, injected = 1;
    return VK_ERROR_OUT_OF_HOST_MEMORY;
  }
  return __real_vkResetCommandBuffer(b, f);
}
VkResult __real_vkBeginCommandBuffer(VkCommandBuffer, const VkCommandBufferBeginInfo *);
VkResult __wrap_vkBeginCommandBuffer(VkCommandBuffer b, const VkCommandBufferBeginInfo *i) {
  if (armed && mode == 3) {
    armed = 0, injected = 1;
    return VK_ERROR_OUT_OF_HOST_MEMORY;
  }
  return __real_vkBeginCommandBuffer(b, i);
}
VkResult __real_vkQueueSubmit(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
VkResult __wrap_vkQueueSubmit(VkQueue q, uint32_t n, const VkSubmitInfo *i, VkFence f) {
  if (injected) submissions++;
  return __real_vkQueueSubmit(q, n, i, f);
}
VkResult __real_vkQueuePresentKHR(VkQueue, const VkPresentInfoKHR *);
VkResult __wrap_vkQueuePresentKHR(VkQueue q, const VkPresentInfoKHR *i) {
  if (injected) presents++;
  return __real_vkQueuePresentKHR(q, i);
}
int main(int argc, char **argv) {
  assert(argc == 2);
  mode = argv[1][0] - '0';
  assert(SDL_Init(SDL_INIT_VIDEO));
  SDL_Window *window = SDL_CreateWindow("Frame failure test", 64, 64, SDL_WINDOW_VULKAN);
  assert(window);
  VK2DStartupOptions options = {.enableDebug = true, .quitOnError = false, .maxTextures = 4};
  VK2DRendererConfig config = {VK2D_MSAA_1X, VK2D_SCREEN_MODE_VSYNC, VK2D_FILTER_TYPE_NEAREST};
  assert(vk2dRendererInit(window, config, &options) == VK2D_SUCCESS);
  VK2DRenderer renderer = vk2dRendererGetPointer();
  if (strstr(vk2dRendererGetDeviceProperties()->deviceName, "Mock")) {
    vk2dRendererQuit(), SDL_DestroyWindow(window), SDL_Quit();
    return 77;
  }
  armed = 1;
  for (unsigned i = 0; i < renderer->swapchainImageCount + 5 && !injected; i++) {
    SDL_PumpEvents();
    vk2dRendererPresent();
  }
  assert(injected && !renderer->procedStartFrame && renderer->frameStartFailed && vk2dStatusFatal());
  if (mode == 1) {
    assert(resets == 0);
    assert(renderer->imagesInFlight[renderer->scImageIndex] == priorImageFence);
  }
  assert(submissions == 0 && presents == 0);
  (void)vk2dStatus();
  vk2dRaise(VK2D_STATUS_BAD_ASSET, "Clear the previous status for the retry test.");
  vk2dRendererPresent();
  assert(!renderer->procedStartFrame && submissions == 0 && presents == 0);
  vk2dRendererQuit();
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
