/* How much of the stage the composition shows: as much as the window's shape asks for, or the width
 * a session holds for both of its players. */
#include "view_width.h"

#include "geom.h"
#include "hostwin.h"

enum { NARROWEST = 794, WIDEST = 4096 };

static int held_width;

int hostwin_hold_view_width(int width)
{
    if (width && (width < NARROWEST || width > WIDEST)) return 0;
    held_width = width;
    hostwin_window_geometry(hw.win_w, hw.win_h);
    return 1;
}

int view_width_for_window(int win_w, int win_h, int most)
{
    return held_width ? held_width : (int)geom_compose_width(win_w, win_h, most);
}

int hostwin_view_width(void)
{
    return hw.width;
}

int lf2_wide_width(void)
{
    return hw.width > NARROWEST ? hw.width : 0;
}
