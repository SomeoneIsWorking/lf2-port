#include "launcher.h"

#include "environment.h"

#include <stddef.h>
#include <string.h>

static int is(Lf2EnvironmentKey key, const char *wanted)
{
    const char *value = lf2_environment_get(key);
    return value && strcmp(value, wanted) == 0;
}

int launcher_active(void)
{
    return is(LF2_ENV_LAUNCHER, "1");
}

int launcher_big_picture(void)
{
    return launcher_active() && is(LF2_ENV_LAUNCHER_MODE, "bigpicture");
}

const char *launcher_data_directory(void)
{
    const char *directory = launcher_active() ? lf2_environment_get(LF2_ENV_LAUNCHER_DATA) : NULL;
    return directory && *directory ? directory : NULL;
}
