/* Scripted input: one timing model and one exit report for all three devices.
 *
 * The pad, the keyboard and the mouse each have their own script syntax, and each keeps its
 * own parser here -- what they share is not the syntax but the two things that were only
 * ever right for the pad: WHEN an item fires, and whether anyone finds out that it did not.
 *
 *   LF2_VIRTUAL_PAD    "<button>:<frame>"  or  "<button>@<screen>[+n]"      items split by ,
 *                      (`online` is a screen too: the first frame an online session plays,
 *                      `lobbies`: the first frame the ONLINE page shows an open game, and
 *                      `lobbyleft`: the first frame it shows fewer than it had)
 *   LF2_VIRTUAL_PAD2   the same, second pad                                 items split by ,
 *   LF2_VIRTUAL_PAD3/4 the same, third and fourth pads                       items split by ,
 *   LF2_KEY_SCRIPT     "<vk>:<frame>"      or  "<vk>@<screen>[+n]"          items split by ,
 *   LF2_CLICK_SCRIPT   "<x>,<y>:<frame>"   or  "<x>,<y>@<screen>[+n]"       items split by ;
 *
 * `@<screen>+n/p` presses again every p frames for the rest of the run (p above the hold).
 *
 * Why the screen form matters more than it looks: a frame number is exact and reproducible
 * WITHIN a run, but the frame a screen ARRIVES on is not -- it moves with the data load and
 * with how busy the machine is. Issue #18 went red three times for that and never once for a
 * real regression. `@<screen>` fires n frames after the game first DRAWS that screen, so a
 * press aimed at the match lands in the match however long the load took.
 */
#ifndef LF2_SCRIPT_H
#define LF2_SCRIPT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SCRIPT_PAD0, SCRIPT_PAD1, SCRIPT_PAD2, SCRIPT_PAD3, SCRIPT_KEYS, SCRIPT_CLICKS, SCRIPT_STREAMS };

/* Called once per presented frame, before anything asks script_when(). Notices which of the
 * game's screens are being drawn, which is what the @<screen> form resolves against. */
void script_observe_screens(long frame);
/* An online session began to play; `@online` is the next observed frame. */
void script_observe_session(void);
/* The ONLINE page shows `count` open games; `@lobbies` follows the first nonzero count and
 * `@lobbyleft` the first count below the most shown. */
void script_observe_lobbies(int count);

/* Resolve one item's timing spec -- "1200", "@match", "@charselect+58".
 * Returns the frame it fires on, or -1 with *unresolved set when its screen has not appeared
 * YET. Not-yet is not never: a caller must not report on it, only skip it this frame. */
long script_when(const char *spec, int *unresolved);

/* Per-item accounting, so the exit report can say which items did not happen rather than
 * that something did not. Call script_seen for every item parsed, and script_fired at the
 * moment the input actually goes down. */
void script_seen(int stream, int idx);
void script_fired(int stream, int idx);
void script_bad_item(int stream, int idx); /* unparseable: a name this build does not know */

/* At exit: the screens reached, then one line per configured script with its denominator,
 * then a line naming each item that never fired. */
void script_report(void);

/* ---- live keyboard/mouse script state (win32.c polls these per input query) ----
 *
 * The keyboard and mouse scripts are polled hundreds of times a frame -- every virtual key
 * the game asks about runs through them -- so each parses its environment string once and
 * keeps only the per-poll work: resolving @screen items against the screens seen so far.
 * They live beside script_when because they are its callers, and the parsing used to be
 * re-run on every poll, which perf measured at a fifth of a run's CPU (issue #110). */

/* Scripted-input hold length in presented frames, shared by the key, click and pad scripts:
 * long enough for the game to see a discrete press, short enough that a loaded machine at half
 * speed does not reach the menu's 0.32 s auto-repeat delay. */
enum { SCRIPT_HOLD_FRAMES = 4 };

/* True when any of LF2_KEY_SCRIPT / LF2_AUTOKEY is configured. */
int input_script_key_configured(void);

/* The key script's down-state for one virtual key this frame, plus the autokey schedule's
 * synthetic press if its clock has reached one. */
int input_script_key_down(uint32_t vk);

/* True when either mouse script (LF2_CLICK_SCRIPT / LF2_AUTOCLICK) is configured. */
int input_script_click_configured(void);

/* The mouse position and button state this frame, or 0 with the outputs untouched when no
 * item's window is open. */
int input_script_click_state(int *x, int *y);

#ifdef __cplusplus
}
#endif

#endif
