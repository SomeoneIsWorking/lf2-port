#ifndef LF2_VIDEO_VIEW_WIDTH_H
#define LF2_VIDEO_VIEW_WIDTH_H

#ifdef __cplusplus
extern "C" {
#endif

/* The composition keeps `width` whatever the window does, as both players of a session must see as
 * much of the stage; 0 follows the window again. A width no window could give is refused with 0. */
int hostwin_hold_view_width(int width);
/* The composition's width as it stands. */
int hostwin_view_width(void);
/* The width a window of this size gets, at most `most`. */
int view_width_for_window(int win_w, int win_h, int most);

#ifdef __cplusplus
}
#endif

#endif
