/* The Sprites page's fighter: which sprite is shown, and when it is redrawn. */
#ifndef LF2_SPRITE_PREVIEW_H
#define LF2_SPRITE_PREVIEW_H

#include <SDL3/SDL.h>

extern "C" {
#include "spritefilter.h"
}

namespace lf2::ui {

/* The image source the document names; the render backend resolves it to texture(). */
inline constexpr const char *kSpritePreviewSource = "sprite-preview";

class SpritePreview {
  public:
    SpritePreview() = default;
    SpritePreview(const SpritePreview &) = delete;
    SpritePreview &operator=(const SpritePreview &) = delete;
    ~SpritePreview();

    /* Redraw the standing fighter through `chain` for a UI of `pixels_per_dp`. False when it cannot
     * be drawn, as under the classic renderer, which has no sprite filters. */
    bool draw(const SpriteChain &chain, float pixels_per_dp);
    /* The last one drawn, engine-owned; NULL before the first draw. */
    SDL_Texture *texture() const
    {
        return texture_;
    }

  private:
    SDL_Surface *sheet_ = nullptr;
    bool sheet_tried_ = false;
    SDL_Texture *texture_ = nullptr;
};

} // namespace lf2::ui

#endif
