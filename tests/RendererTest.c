#undef NDEBUG
#include "VK2D/Image.h"
#include "VK2D/Opaque.h"
#include "VK2D/VK2D.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef VK2D_TEST_COUNT_PASSES
static int passBegins;
void __real_vkCmdBeginRenderPass(VkCommandBuffer, const VkRenderPassBeginInfo *, VkSubpassContents);
void __wrap_vkCmdBeginRenderPass(VkCommandBuffer command, const VkRenderPassBeginInfo *begin,
                                 VkSubpassContents contents) {
  passBegins++;
  __real_vkCmdBeginRenderPass(command, begin, contents);
}
#endif

static void testTargetSwitch(VK2DRenderer renderer, VK2DTexture source, VK2DTexture target) {
  VK2DTexture destination = vk2dTextureCreate(16, 16);
  assert(destination);
  vk2dRendererSetTarget(target);
  vk2dRendererDrawTexture(source, 0, 0, 1, 1, 0, 0, 0, 0, 0, 2, 2);
#ifdef VK2D_TEST_COUNT_PASSES
  int before = passBegins;
#endif
  vk2dRendererSetTarget(destination);
  assert(renderer->target == destination);
#ifdef VK2D_TEST_COUNT_PASSES
  assert(passBegins == before + 1);
  before = passBegins;
#endif
  vk2dRendererSetTarget(destination);
  vk2dRendererSetTarget(source);
  assert(renderer->target == destination);
#ifdef VK2D_TEST_COUNT_PASSES
  assert(passBegins == before);
#endif
  vk2dRendererDrawTexture(target, 0, 0, 1, 1, 0, 0, 0, 0, 0, 16, 16);
  vk2dRendererSetTarget(VK2D_TARGET_SCREEN);
  vk2dRendererPresent();
  vk2dRendererWait();
  unsigned char out[16 * 16 * 4];
  assert(vk2dTextureCopyPixels(destination, out));
  assert(out[0] == 0 && out[1] == 255 && out[2] == 0 && out[3] == 255);
  vk2dTextureFree(destination);
  for (int i = 0; i < 4; i++) vk2dRendererPresent();
  assert(!vk2dStatusFatal());
}

static const unsigned char pixels[16] = {255, 0, 0,   255, 0,   255, 0,   255,
                                         0,   0, 255, 255, 255, 255, 255, 255};

static VK2DTexture makeTexture(VK2DImage *image) {
  *image = vk2dImageFromPixels(vk2dRendererGetDevice(), pixels, 2, 2, true);
  assert(*image != NULL);
  return vk2dTextureLoadFromImage(*image);
}

static void frame(VK2DTexture texture, VK2DTexture target) {
  SDL_PumpEvents();
  vk2dRendererSetTarget(target);
  vk2dRendererEmpty();
  for (int i = 0; i < 2600; i++)
    vk2dRendererDrawTexture(texture, 0, 0, 1, 1, 0, 0, 0, 0, 0, 2, 2);
  vk2dRendererSetTarget(VK2D_TARGET_SCREEN);
  vk2dRendererDrawTexture(target, 0, 0, 1, 1, 0, 0, 0, 0, 0, 16, 16);
  vk2dRendererPresent();
  assert(!vk2dStatusFatal());
}

int main(void) {
  assert(SDL_Init(SDL_INIT_VIDEO));
  SDL_Window *window = SDL_CreateWindow("Vulkan2D renderer regression", 64, 64, SDL_WINDOW_VULKAN);
  assert(window != NULL);
  VK2DStartupOptions options = {.enableDebug = true,
                                .quitOnError = true,
                                .stdoutLogging = true,
                                .errorFile = "renderer-test-errors.txt",
                                .maxTextures = 4};
  VK2DRendererConfig config = {VK2D_MSAA_1X, VK2D_SCREEN_MODE_VSYNC, VK2D_FILTER_TYPE_NEAREST};
  assert(vk2dRendererInit(window, config, &options) == VK2D_SUCCESS);
  VK2DRenderer renderer = vk2dRendererGetPointer();
  if (strstr(vk2dRendererGetDeviceProperties()->deviceName, "Mock") != NULL) {
    // the mock ICD runs no GPU work, so uploads never reach a readback: init is all it can prove
    printf("Mock Vulkan device: renderer initialised, GPU checks skipped.\n");
    vk2dRendererQuit();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 77;
  }
  // Exhaust the camera pool, then check invalid indices leave valid cameras alone.
  VK2DCameraSpec original = vk2dCameraGetSpec(VK2D_DEFAULT_CAMERA);
  VK2DCameraSpec camera = original;
  VK2DCameraIndex cameras[VK2D_MAX_CAMERAS];
  int cameraCount = 0;
  VK2DCameraIndex next;
  while ((next = vk2dCameraCreate(camera)) != VK2D_INVALID_CAMERA) {
    assert(cameraCount < VK2D_MAX_CAMERAS);
    cameras[cameraCount++] = next;
  }
  for (int i = 0; i < 2; i++) {
    VK2DCameraIndex invalid = i ? VK2D_MAX_CAMERAS : VK2D_INVALID_CAMERA;
    vk2dCameraUpdate(invalid, camera);
    vk2dCameraSetState(invalid, VK2D_CAMERA_STATE_NORMAL);
    VK2DCameraSpec empty = vk2dCameraGetSpec(invalid);
    assert(empty.w == 0 && empty.h == 0);
    assert(vk2dCameraGetState(invalid) == VK2D_CAMERA_STATE_DELETED);
    vk2dRendererLockCameras(VK2D_DEFAULT_CAMERA);
    vk2dRendererLockCameras(invalid);
    assert(renderer->cameraLocked == VK2D_DEFAULT_CAMERA);
  }
  vk2dRendererUnlockCameras();
  assert(renderer->cameraLocked == VK2D_INVALID_CAMERA);
  assert(vk2dCameraGetSpec(VK2D_DEFAULT_CAMERA).w == original.w);
  assert(cameraCount > 0);
  vk2dCameraSetState(cameras[0], VK2D_CAMERA_STATE_DELETED);
  assert(vk2dCameraCreate(camera) == cameras[0]);
  for (int i = 0; i < cameraCount; i++)
    vk2dCameraSetState(cameras[i], VK2D_CAMERA_STATE_DELETED);
  (void)vk2dStatusMessage();

  VK2DImage image, spareImage, otherImage, overflowImage;
  VK2DTexture texture = makeTexture(&image);
  VK2DTexture other = makeTexture(&otherImage);
  assert(texture != NULL && other != NULL);
  VK2DRendererStats stats = vk2dRendererGetStats();
  assert(stats.uploadSubmissions == 0); // Multiple small images share one pending upload batch.
  unsigned char readback[16];
  assert(vk2dTextureCopyPixels(texture, readback));
  assert(memcmp(readback, pixels, sizeof(pixels)) == 0);
  assert(vk2dRendererGetStats().uploadSubmissions == 1);
  unsigned char green[4] = {0, 255, 0, 255};
  assert(vk2dTextureUpdateRegion(texture, green, 0, 0, 1, 1));
  assert(vk2dTextureCopyPixels(texture, readback));
  assert(memcmp(readback, green, sizeof(green)) == 0);
  assert(memcmp(readback + 4, pixels + 4, sizeof(pixels) - 4) == 0);

  // Large, growing uploads exercise staging reuse and bounded in-flight batches.
  static unsigned char largePixels[264 * 264 * 4];
  for (int i = 0; i < 16; i++) {
    int size = 256 + i % 9;
    VK2DImage large = vk2dImageFromPixels(vk2dRendererGetDevice(), largePixels, size, size, true);
    assert(large != NULL);
    vk2dImageFree(large);
  }
  VK2DTexture target = vk2dTextureCreate(16, 16);
  VK2DTexture spare = makeTexture(&spareImage);
  assert(target != NULL && spare != NULL);
  assert(makeTexture(&overflowImage) == NULL);
  assert(renderer->textureArray[vk2dTextureGetID(texture)].active);
  (void)vk2dStatusMessage();
  vk2dImageFree(overflowImage);

  for (int i = 0; i < 4; i++)
    frame(texture, target);
  stats = vk2dRendererGetStats();
  for (int i = 0; i < 4; i++)
    frame(texture, target);
  VK2DRendererStats after = vk2dRendererGetStats();
  assert(after.descriptorAllocations == stats.descriptorAllocations);
  if (renderer->gpuTimer != VK_NULL_HANDLE) assert(vk2dRendererGetGPUFrameTime() >= 0);
  assert(after.descriptorBytes - stats.descriptorBytes <
         4 * (2601 * sizeof(VK2DDrawCommand) + 8192));
  printf("[TEST] steady frames: 0 new descriptors; %llu upload bytes for 10404 sprites\n",
         (unsigned long long)(after.descriptorBytes - stats.descriptorBytes));

  // Re-setting the active blend mode must leave the pending batch alone; a real change flushes.
  VK2DBlendMode activeBlend = vk2dRendererGetBlendMode();
  VK2DBlendMode otherBlend = activeBlend == VK2D_BLEND_MODE_ADD ? VK2D_BLEND_MODE_BLEND
                                                                 : VK2D_BLEND_MODE_ADD;
  SDL_PumpEvents();
  vk2dRendererSetTarget(VK2D_TARGET_SCREEN);
  vk2dRendererEmpty();
  vk2dRendererDrawTexture(texture, 0, 0, 1, 1, 0, 0, 0, 0, 0, 2, 2);
  uint64_t flushesBefore = vk2dRendererGetStats().batchFlushes;
  vk2dRendererSetBlendMode(activeBlend);
  assert(vk2dRendererGetStats().batchFlushes == flushesBefore);
  vk2dRendererSetBlendMode(otherBlend);
  assert(vk2dRendererGetStats().batchFlushes == flushesBefore + 1);
  vk2dRendererSetBlendMode(activeBlend);
  vk2dRendererPresent();
  assert(!vk2dStatusFatal());
  printf("[TEST] blend setter: redundant set flushes 0 batches, real change flushes 1\n");

  // Retired targets hand their camera sets back once the GPU is done with them, so repeated
  // create/destroy cycles stop allocating descriptor sets. Every slot is taken, so lend the churn
  // the slot of `other` and put it back afterwards; freed slots return only after a few frames.
  vk2dTextureFree(other);
  vk2dImageFree(otherImage);
  for (int i = 0; i < 4; i++)
    frame(texture, target);
  testTargetSwitch(renderer, texture, target);
  if (vk2dRendererGetLimits().maxMSAA >= VK2D_MSAA_4X) {
    config.msaa = VK2D_MSAA_4X;
    vk2dRendererSetConfig(config);
    for (int i = 0; i < 3; i++) frame(texture, target);
    testTargetSwitch(renderer, texture, target);
    config.msaa = VK2D_MSAA_1X;
    vk2dRendererSetConfig(config);
    for (int i = 0; i < 3; i++) frame(texture, target);
  }
  for (int i = 0; i < 8; i++) {
    VK2DTexture churn = vk2dTextureCreate(16, 16);
    assert(churn != NULL);
    vk2dTextureFree(churn);
    for (int f = 0; f < 4; f++)
      frame(texture, target);
  }
  uint64_t churnWarm = vk2dRendererGetStats().descriptorAllocations;
  for (int i = 0; i < 32; i++) {
    VK2DTexture churn = vk2dTextureCreate(16, 16);
    assert(churn != NULL);
    vk2dTextureFree(churn);
    for (int f = 0; f < 4; f++)
      frame(texture, target);
  }
  uint64_t churnAfter = vk2dRendererGetStats().descriptorAllocations;
  printf("[TEST] target churn: %llu descriptor allocations after warmup, %llu after 32 cycles\n",
         (unsigned long long)churnWarm, (unsigned long long)churnAfter);
  assert(churnAfter == churnWarm);
  other = makeTexture(&otherImage);
  assert(other != NULL);

  unsigned char targetPixels[16 * 16 * 4];
  vk2dRendererWait();
  assert(vk2dTextureCopyPixels(target, targetPixels));
  assert(memcmp(targetPixels, green, sizeof(green)) == 0);
  assert(memcmp(targetPixels + 4, green, sizeof(green)) == 0);
  assert(memcmp(targetPixels + 16 * 4, pixels + 8, 8) == 0);

  // Free a texture still referenced by recorded work. Its slot cannot be reused until that work
  // ends.
  uint32_t spareID = vk2dTextureGetID(spare);
  vk2dRendererDrawTexture(spare, 0, 0, 1, 1, 0, 0, 0, 0, 0, 2, 2);
  vk2dTextureFree(spare);
  vk2dImageFree(spareImage);
  assert(renderer->textureArray[spareID].active);
  vk2dRendererWait(); // Waiting for submitted work must not destroy resources in this recorded
                      // frame.
  assert(renderer->textureArray[spareID].active);
  for (int i = 0; i < 3; i++)
    frame(texture, target);
  assert(!renderer->textureArray[spareID].active);
  spare = makeTexture(&spareImage);
  assert(spare != NULL && vk2dTextureGetID(spare) == spareID);

  // Recreate targets at a different sample count, then verify rendering and readback again.
  if (vk2dRendererGetLimits().maxMSAA >= VK2D_MSAA_4X) {
    config.msaa = VK2D_MSAA_4X;
    vk2dRendererSetConfig(config);
    for (int i = 0; i < 3; i++)
      frame(texture, target);
    printf("[TEST] MSAA change: swapchain rebuilt in %.2f ms\n",
           vk2dRendererGetStats().swapchainResetMs);
    vk2dRendererWait();
    assert(vk2dTextureCopyPixels(target, targetPixels));
    assert(memcmp(targetPixels, green, sizeof(green)) == 0);
  }
  // Resize and minimize must return to the application without recording stale command buffers.
  assert(SDL_SetWindowSize(window, 80, 96));
  for (int i = 0; i < 3; i++)
    frame(texture, target);
  printf("[TEST] resize: swapchain rebuilt in %.2f ms\n", vk2dRendererGetStats().swapchainResetMs);
  assert(SDL_MinimizeWindow(window));
  uint64_t deadline = SDL_GetTicks() + 1000;
  while (!(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) && SDL_GetTicks() < deadline) {
    SDL_PumpEvents();
    SDL_Delay(10);
  }
  if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
    uint64_t start = SDL_GetTicks();
    vk2dRendererPresent();
    assert(SDL_GetTicks() - start < 1000 && !renderer->procedStartFrame);
    vk2dRendererDrawTexture(texture, 0, 0, 1, 1, 0, 0, 0, 0, 0, 2, 2);
    vk2dRendererClear();
    assert(!vk2dStatusFatal());
  }
  assert(SDL_RestoreWindow(window));
  SDL_RaiseWindow(window);
  deadline = SDL_GetTicks() + 2000;
  do {
    SDL_PumpEvents();
    SDL_Delay(10);
    vk2dRendererPresent();
  } while (!renderer->procedStartFrame && SDL_GetTicks() < deadline);
  if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) {
    assert(renderer->procedStartFrame);
    frame(texture, target);
  } else {
    puts("[TEST] Compositor kept the window minimized after the restore request.");
  }
  assert(vk2dSlangLoad("renderer-test-missing-file.slang") == NULL);
  assert(strstr(vk2dStatusMessage(), "renderer-test-missing-file.slang") != NULL);
  vk2dTextureFree(spare);
  vk2dImageFree(spareImage);
  vk2dTextureFree(other);
  vk2dImageFree(otherImage);
  vk2dTextureFree(texture);
  vk2dImageFree(image);
  vk2dTextureFree(target);
  char *cachePath = NULL;
  if (renderer->pipelineCachePath != NULL) {
    cachePath = malloc(strlen(renderer->pipelineCachePath) + 1);
    assert(cachePath != NULL);
    strcpy(cachePath, renderer->pipelineCachePath);
  }
  vk2dRendererQuit();
  // Reopen a warm cache, then confirm a truncated cache falls back to fresh compilation.
  assert(vk2dRendererInit(window, config, &options) == VK2D_SUCCESS);
  vk2dRendererQuit();
  if (cachePath != NULL) {
    FILE *cache = fopen(cachePath, "wb");
    if (cache != NULL) {
      assert(fwrite("bad", 1, 3, cache) == 3);
      fclose(cache);
      assert(vk2dRendererInit(window, config, &options) == VK2D_SUCCESS);
      vk2dRendererQuit();
    }
    free(cachePath);
  }
  SDL_DestroyWindow(window);
  SDL_Quit();
  puts("[TEST] Renderer uploads, readback, descriptors, retirement and MSAA: PASS");
  return 0;
}
