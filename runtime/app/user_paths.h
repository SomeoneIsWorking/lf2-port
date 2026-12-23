#ifndef LF2_USER_PATHS_H
#define LF2_USER_PATHS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The port's own files, in the platform's user-data directory. Every path here is UTF-8. */
int user_paths_config_file(char *output, size_t capacity, int create_directory, char *error, size_t error_capacity);
/* Put them straight into `directory` instead: a launcher's folder, or the Android app's storage. */
int user_paths_use_directory(const char *directory);
/* When that folder holds nothing of the port's yet, copy the player's settings there from the
 * platform's directory, whole or not at all; the originals stay as they are. */
int user_paths_bring_settings(char *error, size_t error_capacity);
/* Where a ZIP or installer the player chose is unpacked. */
int user_paths_import_directory(char *output, size_t capacity, char *error, size_t error_capacity);
/* The port's own copy of the game, for a launcher that keeps everything in one folder. */
int user_paths_game_directory(char *output, size_t capacity, char *error, size_t error_capacity);
/* The directory itself, which exists after this. */
int user_paths_data_directory(char *output, size_t capacity, char *error, size_t error_capacity);
/* Files of this process's own, which nothing keeps once the process is gone. */
int user_paths_scratch_directory(char *output, size_t capacity, char *error, size_t error_capacity);

#ifdef __cplusplus
}
#endif

#endif
