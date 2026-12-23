#include "environment.h"
#include "guest.h"
#include "com.h"
#include "hostwin.h"
#include "config.h"
#include "lf2_log.h"
#include "paths.h"
#include "port_entry.h"
#include "user_paths.h"
#include "game_data.h"
#include "game_selection.h"
#include "launcher.h"
#include "setup_screen.h"
#include "update.h"
#ifdef __ANDROID__
#include "android_bridge.h"
#endif

void import_stats_report(void);
void scan_prof_report(void);
void load_span_report(void);
void mix_dump_close(void);
void blt_stack_report(void);
void loadprof_report(void);

void ddraw_register(void);
void dsound_register(void);
void dshow_register(void);

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_filesystem.h>

/* The selection of `--game <path>` or `--game=<path>`: an installer, a ZIP, a folder or lf2.exe. */
static const char *game_argument(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--game=", 7) == 0) return argv[i] + 7;
        if (strcmp(argv[i], "--game") == 0 && i + 1 < argc) return argv[i + 1];
    }
    return NULL;
}

static int remember_game(const char *source, GameData *game)
{
    if (config_set("game_dir", game->root) && config_set("game_source", source) && config_save()) return 1;
    snprintf(game->error, sizeof game->error,
             "The game files are valid, but the selected location could not be saved.\n\n%s", game->root);
    return 0;
}

/* Under a launcher the game plays from a copy in the launcher's folder: it writes beside itself, and
 * the player's own files stay as they are. */
static int keep_launcher_copy(const char *executable, GameData *game)
{
    char copy[GAME_DATA_PATH_CAPACITY];
    return user_paths_game_directory(copy, sizeof copy, game->error, sizeof game->error) &&
           game_selection_copy(executable, copy, config_get("game_dir"), game->error, sizeof game->error) &&
           game_data_validate_root(copy, game);
}

/* An archive is unpacked once: the same selection finds what it made the last time. */
static int prepare_selection(const char *source, GameData *game)
{
    const char *known = config_get("game_source");
    if (known && strcmp(known, source) == 0) {
        char copy[GAME_DATA_PATH_CAPACITY];
        const char *root = config_get("game_dir");
        if (launcher_data_directory())
            root = user_paths_game_directory(copy, sizeof copy, game->error, sizeof game->error) ? copy : NULL;
        if (root && game_data_validate_root(root, game)) return 1;
    }
    char executable[GAME_DATA_PATH_CAPACITY];
    if (!game_selection_resolve(source, executable, sizeof executable, game->error, sizeof game->error)) return 0;
    if (launcher_data_directory() ? !keep_launcher_copy(executable, game)
                                  : !game_data_validate_executable(executable, game))
        return 0;
    return remember_game(source, game);
}

static int prepare_game_data(int argc, char **argv, GameData *game)
{
#ifdef __EMSCRIPTEN__
    if (argc > 1 && strcmp(argv[1], "--import") == 0) {
        char executable[GAME_DATA_PATH_CAPACITY];
        char error[GAME_DATA_ERROR_CAPACITY];
        if (!game_selection_resolve("/opfs/incoming/input.zip", executable, sizeof executable, error, sizeof error)) {
            snprintf(game->error, sizeof game->error, "%s", error);
            return 0;
        }
        if (!game_data_validate_executable(executable, game) || !game_data_activate(game)) return 0;
        if (!config_set("game_dir", game->root) || !config_save()) {
            snprintf(game->error, sizeof game->error, "the imported LF2 install could not be saved");
            return 0;
        }
        remove("/opfs/incoming/input.zip");
        return 1;
    }
#endif
    const char *selection = game_argument(argc, argv);
    if (selection) {
        memset(game, 0, sizeof *game);
        if (prepare_selection(selection, game) && game_data_activate(game)) return 1;
        lf2_log_writef(LF2_LOG_ERROR, "startup", "%s: %s", selection, game->error);
    }
    const int force_selection = selection != NULL || (argc > 1 && strcmp(argv[1], "--select-game") == 0);
    const char *explicit_executable =
        force_selection ? NULL : (argc > 1 ? argv[1] : lf2_environment_get(LF2_ENV_GAME_EXE));
    char *working_directory = SDL_GetCurrentDirectory();
    if (!working_directory) {
        lf2_log_writef(LF2_LOG_INFO, "main", "startup: cannot resolve the working directory: %s\n", SDL_GetError());
        return 0;
    }

    const char *configured_root = config_get("game_dir");
    /* The launcher may have moved its folder since the path was saved. */
    char launcher_copy[GAME_DATA_PATH_CAPACITY];
    if (launcher_data_directory() &&
        user_paths_game_directory(launcher_copy, sizeof launcher_copy, game->error, sizeof game->error))
        configured_root = launcher_copy;
#ifdef __ANDROID__
    char android_root[GAME_DATA_PATH_CAPACITY];
    if (android_bridge_game_root(android_root, sizeof android_root)) configured_root = android_root;
#endif
    if (!force_selection && game_data_discover(explicit_executable, configured_root,
                                               lf2_environment_get(LF2_ENV_APPIMAGE), working_directory, game)) {
        SDL_free(working_directory);
        if (game_data_activate(game)) return 1;
    } else {
        SDL_free(working_directory);
    }

    if (force_selection && !selection) {
        snprintf(game->error, sizeof game->error,
                 "Choose the original LF2 v2.0a installer, lf2.exe inside its complete tree, or a ZIP of that "
                 "tree.\n\n"
                 "The selected tree will replace the saved game-file location.");
    }

    for (;;) {
        char executable[GAME_DATA_PATH_CAPACITY];
        /* The screen resolves and validates before it returns, so a wrong file
         * is answered inside it; reaching here means the player chose a real
         * LF2 v2.0a install and only this port's own bookkeeping is left. */
        const SetupScreenResult choice =
            setup_screen_run(game->error, executable, sizeof executable, game->error, sizeof game->error);
        /* The player has seen this version work, whatever they chose. */
        if (choice != SETUP_SCREEN_ERROR) update_confirm_started();
        if (choice != SETUP_SCREEN_RESOLVED) return 0;
        if (launcher_data_directory() ? !keep_launcher_copy(executable, game)
                                      : !game_data_validate_executable(executable, game))
            continue;
#ifdef __ANDROID__
        char committed_root[GAME_DATA_PATH_CAPACITY];
        if (!android_bridge_commit_game_tree(game->root, committed_root, sizeof committed_root, game->error,
                                             sizeof game->error))
            continue;
        if (!game_data_validate_root(committed_root, game)) continue;
#endif
        if (!game_data_activate(game)) continue;
        if (!config_set("game_dir", game->root)) {
            snprintf(game->error, sizeof game->error, "The selected game-data path is too long to save:\n%s",
                     game->root);
            continue;
        }
        if (!config_save()) {
            snprintf(game->error, sizeof game->error,
                     "The game files are valid, but the selected location could not be saved.\n\n%s", game->root);
            continue;
        }
        return 1;
    }
}

/* Everything this process still has to say, save and close, once: from main's end, or from the exit()
 * the guest's CRT can call instead of returning. */
static void shut_down(void)
{
    static int done;
    if (done) return;
    done = 1;
    /* A player who closed the window saw the game run, however early. */
    if (hostwin_quit_requested()) update_confirm_started();
    lf2_paths_remove_scratch();
    loadprof_report();
    blt_stack_report();
    mix_dump_close();
    load_span_report();
    scan_prof_report();
    import_stats_report();
    hostwin_shutdown();
}

static int run(int argc, char **argv)
{
#ifdef __ANDROID__
    if (!android_bridge_initialize()) return 2;
#endif
    const char *launcher_data = launcher_data_directory();
    if (launcher_data && !user_paths_use_directory(launcher_data)) {
        lf2_log_writef(LF2_LOG_ERROR, "startup", "the launcher's data directory is unusable: %s", launcher_data);
        return 2;
    }
    char scratch[1024];
    char scratch_error[256];
    if (launcher_data && !user_paths_bring_settings(scratch_error, sizeof scratch_error))
        lf2_log_writef(LF2_LOG_ERROR, "startup", "%s", scratch_error);
    config_load();
    if (!user_paths_scratch_directory(scratch, sizeof scratch, scratch_error, sizeof scratch_error) ||
        !lf2_paths_set_scratch_directory(scratch)) {
        lf2_log_writef(LF2_LOG_ERROR, "startup", "no scratch directory: %s %s\n", scratch_error, scratch);
        return 2;
    }
    update_begin();
    GameData game;
    if (!prepare_game_data(argc, argv, &game)) return 2;
    guest_init();
    ddraw_register();
    dsound_register();
    dshow_register();
    com_init();
    guest_load_image("lf2.exe");
    lf2_log_write(LF2_LOG_INFO, "startup", "authenticated image loaded; using native entry and x86port JIT");
    atexit(shut_down);

    const int code = port_entry_run();
    shut_down();
    return code;
}

int main(int argc, char **argv)
{
    int code;
    if (update_startup(argc, argv, &code)) return code;
    return update_finish(run(argc, argv));
}
