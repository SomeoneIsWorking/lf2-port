#include "main_loop.h"
#include "lf2_symbols.h"

#include "guest.h"
#include "guest_calls.h"
#include "hostwin.h"

static uint32_t previous_tick;

void main_loop_run_game_frame(void)
{
    const uint32_t args[] = {LD32(LF2_g_FrameArgument)};
    call_guest_cdecl(LF2_Game_RunFrame, args, 1, LF2_WinMain_AfterRunFrame);
    if ((int32_t)R(EAX) < 0) call_guest_no_args(LF2_DirectDraw_Restore, LF2_WinMain_AfterDirectDrawRestore);
}

static void pump_guest_messages(void)
{
    call_guest_no_args(LF2_Window_PumpMessage, LF2_WinMain_AfterDispatchMessage);
}

static void guest_sleep(uint32_t milliseconds)
{
    const uint32_t args[] = {milliseconds};
    call_import(LF2_Iat_Sleep, args, 1, 0, LF2_WinMain_AfterSleep);
}

static void advance_frame_counter(void)
{
    uint32_t frame = LD32(LF2_g_FrameCounter) + 1;
    if (frame >= 60) frame = 0;
    ST32(LF2_g_FrameCounter, frame);
}

void main_loop_start(void)
{
    previous_tick = guest_time_ms();
}

int main_loop_advance(void)
{
    for (;;) {
        pump_guest_messages();
        if (hostwin_quit_requested()) return 0;

        /* >= not >: the quantised guest clock can rest exactly on the period. */
        const uint32_t interval = LD32(LF2_g_FastPacing) ? 33 : 3;
        uint32_t now = guest_time_ms();
        const uint32_t elapsed = now - previous_tick;
        int ran = 0;
        if (elapsed >= interval) {
            if (elapsed > 100) previous_tick = now - 100;
            main_loop_run_game_frame();
            previous_tick += interval;
            ran = 1;
        }

        now = guest_time_ms();
        const int32_t remaining = (int32_t)(previous_tick - now + interval);
        if (remaining > 0) guest_sleep((uint32_t)(remaining > 5 ? 5 : remaining));
        advance_frame_counter();
        if (ran) return 1;
    }
}

MainLoopState main_loop_state(void)
{
    return (MainLoopState){.previous_tick = previous_tick};
}

void main_loop_restore(MainLoopState state)
{
    previous_tick = state.previous_tick;
}
