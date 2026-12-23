/* update.h where the port does not replace itself: Android's installer does it, and a web page is
 * always the newest. */
#include "update.h"

#ifdef __ANDROID__
#include "android_bridge.h"
#include "launcher.h"
#endif

int update_startup(int argc, char **argv, int *code)
{
    (void)argc;
    (void)argv;
    *code = 0;
    return 0;
}

void update_begin(void)
{
}

void update_confirm_started(void)
{
}

int update_finish(int code)
{
    return code;
}

int update_by_system(void)
{
#ifdef __ANDROID__
    return !launcher_active();
#else
    return 0;
#endif
}

void update_request(void)
{
#ifdef __ANDROID__
    if (update_by_system()) android_bridge_request_update();
#endif
}
