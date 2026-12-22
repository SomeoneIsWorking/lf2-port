#include "sprite_preview.h"

#include <cmath>

extern "C" {
#include "engine.h"
#include "engine_preview.h"
#include "hostwin.h"
#include "paths.h"
}

namespace lf2::ui {
namespace {

/* menu.rcss: the side of `face`. */
constexpr float kFaceDp = 150.0f;
/* Woody's standing frames are the first four of his sheet's 80 pixel cells, one pixel of which is
 * the grid line. Each is held four game ticks. */
constexpr int kCell = 80;
constexpr int kFrames = 4;
constexpr Uint64 kFrameMs = 133;
/* A light, plain ground: the outline and the inner contour are dark. */
constexpr SDL_FColor kGround = {0.58f, 0.74f, 1.0f, 1.0f};

SDL_Surface *load_sheet()
{
    SDL_Surface *file = SDL_LoadBMP(lf2_host_path("sprite\\sys\\woody_0.bmp"));
    if (!file) return nullptr;
    /* LF2's own colour key: pure black is clear. */
    SDL_SetSurfaceColorKey(file, true, SDL_MapSurfaceRGB(file, 0, 0, 0));
    SDL_Surface *sheet = SDL_ConvertSurface(file, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(file);
    return sheet;
}

} // namespace

SpritePreview::~SpritePreview()
{
    SDL_DestroySurface(sheet_);
}

bool SpritePreview::draw(const SpriteChain &chain, float pixels_per_dp)
{
    if (!engine_enabled()) return false;
    if (!sheet_tried_) {
        sheet_tried_ = true;
        sheet_ = load_sheet();
    }
    if (!sheet_) return false;
    const int frame = static_cast<int>((SDL_GetTicks() / kFrameMs) % kFrames);
    const EnginePreviewSprite sprite = {sheet_, SDL_Rect{frame * kCell, 0, kCell - 1, kCell - 1}, lf2_world_scale(),
                                        kGround};
    SDL_Texture *drawn = engine_preview_draw(&sprite, &chain, static_cast<int>(std::lround(kFaceDp * pixels_per_dp)));
    if (drawn) texture_ = drawn;
    return drawn != nullptr;
}

} // namespace lf2::ui
