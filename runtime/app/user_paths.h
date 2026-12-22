#ifndef LF2_USER_PATHS_H
#define LF2_USER_PATHS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Compose the port-owned settings filename below Lucent's platform user-data directory. */
int user_paths_config_file(char *output, size_t capacity, int create_directory, char *error, size_t error_capacity);
/* Write everything below `directory` instead of the platform's user-data directory. */
int user_paths_use_directory(const char *directory);
/* The port's own copy of the game, for a launcher that keeps everything in one folder. */
int user_paths_game_directory(char *output, size_t capacity, char *error, size_t error_capacity);
/* Where the embedded ZeroTier node keeps its identity, so a player's code stays the same. */
int user_paths_zerotier_directory(char *output, size_t capacity, char *error, size_t error_capacity);
/* Files of this process's own, which nothing keeps once the process is gone. */
int user_paths_scratch_directory(char *output, size_t capacity, char *error, size_t error_capacity);

#ifdef __cplusplus
}
#endif

#endif
