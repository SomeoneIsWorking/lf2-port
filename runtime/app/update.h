#ifndef LF2_UPDATE_H
#define LF2_UPDATE_H

/* A newer version of the port. On Linux, Windows and macOS the port finds it, installs it and starts
 * it (update.cpp, over shared/self-update; LF2_SELF_UPDATE is defined there). On Android the app
 * asks the system's installer, and a web page is always the newest. */

#ifdef __cplusplus
extern "C" {
#endif

/* The first call in main. Nonzero: this process was only a part of an update, and ends with `code`. */
int update_startup(int argc, char **argv, int *code);
/* Once the settings are read: looks for a newer version if the player lets it. */
void update_begin(void);
/* The game runs: a version that never gets here is replaced by the one before it. */
void update_confirm_started(void);
/* The last call in main, with everything saved and closed: starts the new version when the player
 * asked for it, otherwise returns `code`. */
int update_finish(int code);

/* Whether the system's own flow does it (Android), and the player's request for it. */
int update_by_system(void);
void update_request(void);

#ifdef __cplusplus
}
#endif

#if defined(__cplusplus) && defined(LF2_SELF_UPDATE)
#include <self_update/self_update.h>

namespace lf2::update {

/* False under a launcher that brings new versions itself. */
[[nodiscard]] bool offered();
[[nodiscard]] self_update::Status status();
/* This build's version, "1.2.3". */
[[nodiscard]] const char *own_version();
void check_now();
void install();
/* At Step::Ready: closes the game, and the new version starts in its place. */
void restart();
void open_release_page();

} // namespace lf2::update
#endif

#endif
