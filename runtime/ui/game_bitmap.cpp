#include "game_bitmap.h"

#include <fstream>
#include <iterator>
#include <vector>

extern "C" {
#include "lf2_log.h"
#include "paths.h"
}

namespace lf2::ui {

/* The game runs with its own folder as the working directory. SDL_LoadBMP does not look there on
 * Android: SDL reads a relative path from the app's storage folder. So the file is opened here. */
SDL_Surface *load_game_bitmap(const char *guest_path)
{
    std::ifstream file(lf2_host_path(guest_path), std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    SDL_Surface *bitmap =
        bytes.empty() ? nullptr : SDL_LoadBMP_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true);
    if (!bitmap)
        lf2_log_writef(LF2_LOG_INFO, "menu", "%s: %s\n", guest_path, bytes.empty() ? "cannot be read" : SDL_GetError());
    return bitmap;
}

} // namespace lf2::ui
