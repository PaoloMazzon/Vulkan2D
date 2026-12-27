#define SDL_MAIN_HANDLED
#include "../debug.c"
#include "VK2D/VK2D.h"
#include "VK2D/Validation.h"
#include <SDL3/SDL_vulkan.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>

/************************ Constants ************************/
const float WINDOW_WIDTH = 800;
const float WINDOW_HEIGHT = 600;

#define GRID_W 16
#define GRID_H 7
#define TILE_SCALE 3.0f
#define SPRITE_SCALE 4.0f
#define GRID_X 16.0f
#define GRID_Y 76.0f

static inline float clampf(float x, float lo, float hi) {
  return x < lo ? lo : x > hi ? hi : x;
}

// A smooth field in [0, 1] over the grid: 0 is lit, 1 is dark. Light radiates from (lx, ly),
// measured in tiles. Since every tile samples this at its corners (which neighbours share), the
// tiles blend with no seams.
static float darkness(float lx, float ly, float cx, float cy) {
  float d = sqrtf((cx - lx) * (cx - lx) + (cy - ly) * (cy - ly)) / 6.0f;
  return clampf(d * d, 0, 1);
}

int main(int argc, const char *argv[]) {
  // Basic SDL setup
  SDL_Init(SDL_INIT_EVENTS);
  SDL_Window *window = SDL_CreateWindow("VK2D", WINDOW_WIDTH, WINDOW_HEIGHT, SDL_WINDOW_VULKAN);
  SDL_Event e;
  bool quit = false;
  if (window == NULL) return -1;

  // Initialize vk2d
  VK2DRendererConfig config = {VK2D_MSAA_1X, VK2D_SCREEN_MODE_TRIPLE_BUFFER,
                               VK2D_FILTER_TYPE_NEAREST};
  vec4 clear = {0.2f, 0.25f, 0.35f, 1.0f};
  VK2DStartupOptions options = {
      .quitOnError = true,
      .errorFile = "vk2derror.txt",
      .enableDebug = true,
      .stdoutLogging = true,
  };
  if (vk2dRendererInit(window, config, &options) < 0) return -1;

  // Delta and fps
  double lastTime = SDL_GetPerformanceCounter();
  double delta = 0;
  double time = 0;

  // Load assets
  debugInit(window);
  VK2DTexture texTile = vk2dTextureLoad("assets/caveguy.png");
  float tileW = vk2dTextureWidth(texTile);
  float tileH = vk2dTextureHeight(texTile);

  // Corner arrays are always top-left, top-right, bottom-left, bottom-right. Shade darkens rgb
  // toward black (0 none, 1 full) and fade lowers alpha (0 none, 1 invisible); both interpolate
  // across the quad
  const float none[4] = {0, 0, 0, 0};
  const float vertFade[4] = {0, 0, 1, 1};
  const float horShade[4] = {0, 1, 0, 1};
  const float diagonal[4] = {0, 0.5f, 0.5f, 1};
  const char *labels[5] = {"flat", "fade", "shade", "diag", "flip"};

  while (!quit) {
    delta =
        ((double)SDL_GetPerformanceCounter() - lastTime) / (double)SDL_GetPerformanceFrequency();
    lastTime = SDL_GetPerformanceCounter();
    time += delta;

    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) {
        quit = true;
      }
    }
    SDL_PumpEvents();

    // Light spot position in tiles: the mouse if it is over the grid, otherwise a slow orbit
    float mx, my;
    SDL_GetMouseState(&mx, &my);
    float lx = (mx - GRID_X) / (tileW * TILE_SCALE);
    float ly = (my - GRID_Y) / (tileH * TILE_SCALE);
    if (lx < 0 || ly < 0 || lx > GRID_W || ly > GRID_H) {
      lx = GRID_W / 2.0f + cosf((float)time * 0.7f) * GRID_W * 0.35f;
      ly = GRID_H / 2.0f + sinf((float)time * 1.1f) * GRID_H * 0.35f;
    }

    // Clear the screen
    vk2dRendererSetColourMod(clear);
    vk2dRendererClear();
    vk2dRendererSetColourMod(VK2D_DEFAULT_COLOUR_MOD);

    // The tile grid. Each tile gets the field sampled at its four corners; neighbours share corners
    // so no steps show
    for (int y = 0; y < GRID_H; y++) {
      for (int x = 0; x < GRID_W; x++) {
        float shade[4] = {
            darkness(lx, ly, (float)x, (float)y),
            darkness(lx, ly, (float)x + 1, (float)y),
            darkness(lx, ly, (float)x, (float)y + 1),
            darkness(lx, ly, (float)x + 1, (float)y + 1),
        };
        vk2dRendererSetCornerFade(shade, NULL);
        vk2dDrawTextureExt(texTile, GRID_X + (float)x * tileW * TILE_SCALE,
                           GRID_Y + (float)y * tileH * TILE_SCALE, TILE_SCALE, TILE_SCALE, 0, 0, 0);
      }
    }

    // A backdrop so fades are visible: drawn flat, corner fade only applies to textures anyway
    vk2dRendererSetCornerFade(NULL, NULL);
    vk2dRendererSetColourMod(VK2D_WHITE);
    vk2dDrawRectangle(0, 436, WINDOW_WIDTH, 100);
    vk2dRendererSetColourMod(VK2D_DEFAULT_COLOUR_MOD);

    // Single sprites, one corner setup each
    const float *shades[5] = {none, none, horShade, diagonal, diagonal};
    const float *fades[5] = {none, vertFade, none, none, none};
    float sw = tileW * SPRITE_SCALE;
    for (int i = 0; i < 5; i++) {
      float x = 80 + (float)i * 140;
      float xscale = SPRITE_SCALE;
      if (i == 4) {
        // Flipping with a negative scale mirrors the texture around x, and the quad's corners flip
        // with the image: the dark corner stays on the same part of the sprite, so it moves to the
        // other side on screen
        xscale = -SPRITE_SCALE;
        x += sw;
      }
      vk2dRendererSetCornerFade(shades[i], fades[i]);
      vk2dDrawTextureExt(texTile, x, 450, xscale, SPRITE_SCALE, 0, 0, 0);
    }

    // Back to flat drawing so nothing else is affected
    vk2dRendererSetCornerFade(NULL, NULL);
    for (int i = 0; i < 5; i++)
      debugRenderFont(80 + (float)i * 140, 546, labels[i]);

    debugRenderOverlay();

    // End the frame
    vk2dRendererPresent();
  }

  // vk2dRendererWait must be called before freeing things
  vk2dRendererWait();
  vk2dTextureFree(texTile);
  debugCleanup();
  vk2dRendererQuit();
  SDL_DestroyWindow(window);
  return 0;
}
