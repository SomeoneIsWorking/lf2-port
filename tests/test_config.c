#include "config.h"
#include "test_environment.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "test_config:%d: %s\n", __LINE__, #condition);                                             \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (0)

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    CHECK(test_set_environment("LF2_CONFIG", ""));
    CHECK(test_set_environment(TEST_USER_DATA_VARIABLE, argv[2]));
    if (strcmp(argv[1], "write") == 0) {
        CHECK(config_set("game_dir", "/games/Little Fighter 2 v2.0a"));
        CHECK(config_save());
        char file[4096];
        snprintf(file, sizeof file, "%s/lf2-port/lf2.cfg", argv[2]);
        FILE *settings = fopen(file, "a"); /* a line from before the = form, and one a launcher wrote */
        CHECK(settings && fputs("lighting off\nfullscreen = on\nsprite_passes=\n", settings) >= 0);
        CHECK(fclose(settings) == 0);
        return 0;
    }

    CHECK(strcmp(argv[1], "read") == 0);
    config_load();
    CHECK(strcmp(config_get("game_dir"), "/games/Little Fighter 2 v2.0a") == 0);
    CHECK(strcmp(config_get("lighting"), "off") == 0);
    CHECK(strcmp(config_get("fullscreen"), "on") == 0);
    CHECK(config_get("sprite_passes") == NULL);
    char file[4096], directory[4096];
    snprintf(directory, sizeof directory, "%s/lf2-port", argv[2]);
    snprintf(file, sizeof file, "%s/lf2.cfg", directory);
    CHECK(remove(file) == 0);
    CHECK(rmdir(directory) == 0);
    puts("config: user data path and space-preserving values passed");
    return 0;
}
