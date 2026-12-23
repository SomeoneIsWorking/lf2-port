#include "lf2_log.h"
#include "lf2_symbols.h"
#include "port_entry.h"

#include "boot_guest.h"
#include "environment.h"
#include "frame_state.h"
#include "guest_calls.h"
#include "main_loop.h"
#ifdef LF2_ONLINE
#include "rollback_check.h"
#endif
#include "online_session.h"
#include "overrides.h"
#include "guest.h"
#include "hostwin.h"
#include "jit_executor.h"
#include "startup_init.h"
#include "update.h"
#include <stdint.h>
#include <stdio.h>

static void construct_guest_globals(void)
{
    /* These are the three actual game constructors from the PE's initializer table. The
     * surrounding MSVC CRT startup is process scaffolding, not game state, and is no longer
     * part of the port's entry path. */
    R(ECX) = LF2_g_TextEntry;
    call_guest_no_args(LF2_TextEntry_Construct, LF2_Init_TextEntry);
    R(ECX) = LF2_g_KeyText;
    call_guest_no_args(LF2_KeyText_Construct, LF2_Init_KeyText);
    R(ECX) = LF2_g_World;
    call_guest_no_args(LF2_World_Construct, LF2_Init_World);
}

static void format_date(uint32_t destination, uint32_t tm)
{
    const uint32_t args[] = {
        destination,  LF2_s_DateFormat, LD32(tm),          LD32(tm + 4),
        LD32(tm + 8), LD32(tm + 12),    LD32(tm + 16) + 1, LD32(tm + 20) + 1900,
    };
    call_import(LF2_Iat_sprintf, args, 8, 1, LF2_WinMain_AfterSprintf);
}

void port_entry_write_dates(void)
{
    R(ESP) -= 8;
    const uint32_t time_value = R(ESP);
    const uint32_t no_destination[] = {0};
    call_import(LF2_Iat_time64, no_destination, 1, 1, LF2_WinMain_AfterTime64);
    ST32(time_value, R(EAX));
    ST32(time_value + 4, R(EDX));

    const uint32_t local_args[] = {time_value};
    uint32_t tm = call_import(LF2_Iat_localtime64, local_args, 1, 1, LF2_WinMain_AfterLocaltimeNow);
    format_date(LF2_g_BuildDate, tm);

    const int64_t now = (int64_t)(uint64_t)LD32(time_value) | ((int64_t)(uint64_t)LD32(time_value + 4) << 32);
    const int64_t update = now + (int64_t)(int32_t)LD32(LF2_g_UpdateDays) * 86400;
    ST32(time_value, (uint32_t)update);
    ST32(time_value + 4, (uint32_t)((uint64_t)update >> 32));
    tm = call_import(LF2_Iat_localtime64, local_args, 1, 1, LF2_WinMain_AfterLocaltimeUpdate);
    format_date(LF2_g_UpdateDate, tm);
    R(ESP) += 8;
}

static int initialise_window(void)
{
    ST32(LF2_g_AdGraphic, 0);
    const uint32_t seed = guest_time_ms();
    const uint32_t seed_args[] = {seed};
    call_import(LF2_Iat_srand, seed_args, 1, 1, LF2_WinMain_AfterSrand);

    const uint32_t critical_args[] = {LF2_g_AdCriticalSection};
    call_import(LF2_Iat_InitializeCriticalSection, critical_args, 1, 0, LF2_WinMain_AfterInitializeCriticalSection);
    const uint32_t co_args[] = {0};
    call_import(LF2_Iat_CoInitialize, co_args, 1, 0, LF2_WinMain_AfterCoInitialize);

    const uint32_t window_args[] = {GUEST_IMAGE_BASE, 10};
    return call_guest_cdecl(LF2_Window_Init, window_args, 2, LF2_WinMain_AfterWindowInit) != 0;
}

static void initialise_ad_tables(void)
{
    if (!call_guest_no_args(LF2_Ad_LoadSet, LF2_WinMain_AfterAdLoadSet) ||
        !call_guest_no_args(LF2_Ad_LoadInfo, LF2_WinMain_AfterAdLoadInfo) ||
        !call_guest_no_args(LF2_Ad_LoadGraphic, LF2_WinMain_AfterAdLoadGraphic))
        call_guest_no_args(LF2_Ad_ResetInfo, LF2_WinMain_AfterAdResetInfo);
}

static void initialise_input_and_sound(void)
{
    const uint32_t cursor_args[] = {0, 0x7f00};
    const uint32_t cursor = call_import(LF2_Iat_LoadCursorA, cursor_args, 2, 0, LF2_WinMain_AfterLoadCursor);
    const uint32_t set_cursor_args[] = {cursor};
    call_import(LF2_Iat_SetCursor, set_cursor_args, 1, 0, LF2_WinMain_AfterSetCursor);

    for (uint32_t i = 0; i < 0x100; ++i) ST8(LF2_g_KeyState + i, 0x75);
    call_guest_no_args(LF2_Joystick_Init, LF2_WinMain_AfterJoystickInit);

    const uint32_t sound_args[] = {LD32(LF2_g_WindowHandle)};
    if (!call_guest_cdecl(LF2_Sound_Init, sound_args, 1, LF2_WinMain_AfterSoundInit))
        lf2_log_writef(LF2_LOG_INFO, "port_entry",
                       "startup: DirectSound initialization failed; continuing without audio\n");
}

static void construct_global_sounds(void)
{
    static const struct {
        uint32_t object;
        uint32_t path;
        uint32_t return_address;
    } sounds[] = {
        {LF2_g_JoinSound, LF2_s_JoinSound, LF2_WinMain_AfterJoinSound},
        {LF2_g_OkSound, LF2_s_OkSound, LF2_WinMain_AfterOkSound},
        {LF2_g_CancelSound, LF2_s_CancelSound, LF2_WinMain_AfterCancelSound},
        {LF2_g_PassSound, LF2_s_PassSound, LF2_WinMain_AfterPassSound},
        {LF2_g_EndSound, LF2_s_EndSound, LF2_WinMain_AfterEndSound},
    };
    for (unsigned i = 0; i < sizeof sounds / sizeof sounds[0]; ++i) {
        const uint32_t args[] = {sounds[i].path};
        R(ECX) = sounds[i].object;
        push_arguments(args, 1);
        PUSH32(sounds[i].return_address);
        lf2_jit_call(LF2_Sound_Load);
    }
}

/* This many frames in, the game is running. */
enum { WORKING_FRAMES = 50 };

static int run_main_loop(void)
{
    main_loop_start();
#ifdef LF2_ONLINE
    lf2_online_game_loaded();
#endif
    /* LF2_STATE_HASH=<n>: the digest of every nth frame, since each one reads all guest memory. */
    const char *state_hash = lf2_environment_get(LF2_ENV_STATE_HASH);
    const unsigned long hash_every = state_hash ? strtoul(state_hash, NULL, 10) : 0;
#ifdef LF2_ONLINE
    const int rollback_check = lf2_environment_get(LF2_ENV_ROLLBACK_CHECK) != NULL;
#endif
    for (uint32_t logic_frame = 0;; logic_frame++) {
        if (logic_frame == WORKING_FRAMES) update_confirm_started();
#ifdef LF2_ONLINE
        while (lf2_online_holding()) {
            lf2_online_poll();
            if (hostwin_quit_requested()) break;
        }
        int ran;
        if (hostwin_quit_requested()) ran = 0;
        else if (lf2_online_playing()) ran = lf2_online_advance();
        else if (rollback_check) ran = lf2_rollback_check_frame(logic_frame);
        else {
            ran = main_loop_advance();
            lf2_online_poll();
        }
        if (!ran) {
            lf2_online_shutdown();
            return 0;
        }
#else
        const int ran = main_loop_advance();
        if (!ran) return 0;
#endif
        if (hash_every && logic_frame % hash_every == 0) lf2_frame_state_log(logic_frame, hostwin_frames());
    }
}

int port_entry_run(void)
{
    lf2_log_writef(LF2_LOG_INFO, "port_entry",
                   "startup: entering native port entry (guest PE entry and WinMain bypassed)\n");
    construct_guest_globals();
    startup_init_step_begin(STARTUP_INIT_WINDOW, "window");
    const int window_ok = initialise_window();
    startup_init_step_done(STARTUP_INIT_WINDOW, "window");
    if (!window_ok) {
        lf2_log_writef(LF2_LOG_INFO, "port_entry", "startup: DirectDraw/window initialization failed\n");
        return 1;
    }

    startup_init_step_begin(STARTUP_INIT_AD_TABLES, "ad-tables");
    initialise_ad_tables();
    port_entry_write_dates();
    startup_init_step_done(STARTUP_INIT_AD_TABLES, "ad-tables");

    startup_init_step_begin(STARTUP_INIT_INPUT_AND_SOUND, "input-and-sound");
    initialise_input_and_sound();
    startup_init_step_done(STARTUP_INIT_INPUT_AND_SOUND, "input-and-sound");

    const uint32_t frame_surface = LD32(LF2_g_FrameSurface);
    if (!frame_surface) {
        lf2_log_writef(LF2_LOG_INFO, "port_entry", "startup: window initialization produced no frame surface\n");
        return 1;
    }

    /* This is the defining ordering of the custom entry: data construction is complete and
     * one real game frame is presented before the old WinMain's explicit music handoff. */
    lf2_log_writef(LF2_LOG_INFO, "port_entry", "startup: native data initialization begin\n");
    boot_guest_load_data(LF2_g_World, frame_surface);
    lf2_log_writef(LF2_LOG_INFO, "port_entry", "startup: native data initialization complete\n");
    construct_global_sounds();
    main_loop_run_game_frame();
    startup_init_ready();

    const uint32_t music_args[] = {LF2_s_InitialMusic};
    call_guest_cdecl(LF2_Music_Play, music_args, 1, LF2_WinMain_AfterMusicPlay);
    return run_main_loop();
}
