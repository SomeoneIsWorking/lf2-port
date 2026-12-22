/* Device-independent input for the global RmlUi document.
 *
 * The host pump owns SDL events, the input subsystem owns persistent game-action mappings,
 * and this module translates both into UI semantics. The document therefore does not know
 * which keyboard or controller produced Up, Confirm, or Cancel.
 */
#ifndef LF2_RMLUI_INPUT_H
#define LF2_RMLUI_INPUT_H

#include <RmlUi/Core/Context.h>
#include <SDL3/SDL.h>

struct RmlUiInputCallbacks {
    void (*activate)(bool controller);
    void (*cancel)();
    /* One step of the four directions: dx or dy is -1 or +1, the other 0. */
    void (*move)(int dx, int dy);
    /* The next (+1) or previous (-1) page: LB/RB on a pad, Page Up/Down on a keyboard. */
    void (*step_page)(int direction);
    /* The pointer moved over the document. */
    void (*hover)();
};

/* What the player last used, for the prompts the document shows. */
enum class RmlUiInputDevice { Keyboard, Controller, Pointer };
RmlUiInputDevice rmlui_input_device();
void rmlui_input_set_device(RmlUiInputDevice device);

void rmlui_input_reset();
void rmlui_input_block_until_release();

/* Record mapped keyboard/controller edges before the next rendered frame. Returns true when
 * the key belongs to a configured game action and must not also take RmlUi's raw-key route. */
bool rmlui_input_note_event(const SDL_Event &event);

/* Handle pointer events in renderer coordinates. SDL's conversion accounts for window
 * points, drawable pixels, logical presentation, render scale, and the current viewport. */
bool rmlui_input_pointer_event(Rml::Context &context, SDL_Renderer &renderer, const SDL_Event &event);

/* Poll every input device through the shipping mappings. Polling complements event edges:
 * virtual and platform controllers are not guaranteed to emit gamepad-class events. */
void rmlui_input_update(Rml::Context &context, const RmlUiInputCallbacks &callbacks);

#endif
