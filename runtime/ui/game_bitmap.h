/* A bitmap from the player's own files, for the menu. */
#ifndef LF2_GAME_BITMAP_H
#define LF2_GAME_BITMAP_H

#include <SDL3/SDL.h>

namespace lf2::ui {

/* `guest_path` is spelled as the game spells it. NULL when the file is missing or no bitmap. */
SDL_Surface *load_game_bitmap(const char *guest_path);

} // namespace lf2::ui

#endif
