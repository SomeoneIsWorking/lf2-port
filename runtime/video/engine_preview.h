/* One sprite drawn on its own by the game's sprite pipeline, for the menu's Sprites page. */
#ifndef LF2_ENGINE_PREVIEW_H
#define LF2_ENGINE_PREVIEW_H

#include <SDL3/SDL.h>

#include "spritefilter.h"

/* engine.c lends the preview its device, sprite pipeline and sampler. */
void engine_preview_init(SDL_Renderer *renderer, SDL_GPUDevice *device, SDL_GPUGraphicsPipeline *pipeline,
                         SDL_GPUSampler *sampler, SDL_GPUTextureFormat depth_format);
void engine_preview_shutdown(void);

typedef struct {
    const SDL_Surface *sheet; /* ARGB8888 with a clear background; outlives the engine's texture cache */
    SDL_Rect frame;           /* the sprite's frame in the sheet */
    float magnification;      /* the game's own, which an AUTO pass follows however large this is drawn */
    SDL_FColor background;
} EnginePreviewSprite;

/* Draw the sprite, filling a square of `size` output pixels. Returns the engine-owned texture, which
 * keeps its identity until the size changes, or NULL when the engine cannot draw it. */
SDL_Texture *engine_preview_draw(const EnginePreviewSprite *sprite, const SpriteChain *chain, int size);

#endif
