#ifndef LF2_TEST_ENVIRONMENT_H
#define LF2_TEST_ENVIRONMENT_H

#include <stdlib.h>

/* The variable that names the folder user data goes in. */
#ifdef _WIN32
#define TEST_USER_DATA_VARIABLE "APPDATA"
#elif defined(__APPLE__)
#define TEST_USER_DATA_VARIABLE "HOME"
#else
#define TEST_USER_DATA_VARIABLE "XDG_CONFIG_HOME"
#endif

/* Sets `name` for this process, or removes it when `value` is empty. Returns 1 on success. */
static inline int test_set_environment(const char *name, const char *value)
{
#ifdef _WIN32
    return _putenv_s(name, value) == 0;
#else
    return (*value ? setenv(name, value, 1) : unsetenv(name)) == 0;
#endif
}

#endif
