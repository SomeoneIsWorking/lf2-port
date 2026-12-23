#include "boot_guest.h"
#include "lf2_symbols.h"
#include "startup_init.h"

#include "dsound.h"
#include "guest.h"
#include "jit_executor.h"

static void initialise_local_players(void)
{
    /* No arguments; the function consumes only the synthetic return address. */
    PUSH32(LF2_FrontEnd_Menu_AfterRandomFill);
    lf2_jit_call(LF2_Random_FillTable);

    ST32(LF2_g_PlayerDevice, 1);
    ST32(LF2_g_PlayerDevice + 4, 2);
    ST32(LF2_g_PlayerDevice + 8, 3);
    ST32(LF2_g_PlayerDevice + 12, 4);
}

static int loading_data;

int boot_guest_loading_data(void)
{
    return loading_data;
}

void fn_00419e40(void)
{
    /* fn_00419e40 is the world constructor and the sole owner of its initial top-level mode.
     * Keep the game's complete constructor, then choose the port's actual initial state here:
     * local loader, not the retired front end. This is earlier than the first update and does
     * not reproduce a menu selection, click flag, sound stop, or key/button event. */
    const uint32_t game = R(ECX);
    lf2_jit_call_original(LF2_World_Construct);
    ST8(LF2_g_LocalPlayMarker, 'u');
    ST32(game, BOOT_GUEST_LOAD);
}

void boot_guest_load_data(uint32_t game, uint32_t frame_surface)
{
    /* The guest put both one-time constructors inside two ordinary frame functions. Calling
     * those monoliths during startup also runs launcher/ad update work or the first game-mode
     * update, uses their large MSVC SEH frames, and leaves Cocoa without an event boundary for
     * the entire load. The native initializers below are direct ports of only the guarded
     * DAT_0044d068 and DAT_0044d05c branches. They preserve guest allocations, constructors,
     * constants and ABI, stop at each latch clear, and leave normal updating to the next frame. */
    startup_init_step_begin(STARTUP_INIT_LOCAL_PLAYERS, "local-players");
    audio_initialization_begin();
    initialise_local_players();
    startup_init_step_done(STARTUP_INIT_LOCAL_PLAYERS, "local-players");

    loading_data = 1;
    startup_frontend_initialise();

    startup_init_step_begin(STARTUP_INIT_TRANSIENT_SERVICES, "transient-services");
    PUSH32(LF2_FrontEnd_Menu_AfterFreeBack);
    lf2_jit_call(LF2_Menu_FreeBack);
    ST32(game, BOOT_GUEST_GAME);
    PUSH32(frame_surface);
    PUSH32(LF2_FrontEnd_Menu_AfterVolume);
    lf2_jit_call(LF2_Volume_Update);
    R(ESP) += 4;
    startup_init_step_done(STARTUP_INIT_TRANSIENT_SERVICES, "transient-services");

    startup_world_initialise(game, frame_surface);
    ST32(LF2_g_Click, 0);
    loading_data = 0;
    audio_initialization_end();
}

void fn_0043e940(void)
{
    /* Every loading/progress presenter below fn_0041bc90 reaches this one guest boundary.
     * The startup load is a blocking data operation, not a screen: decline those presents at
     * their game-owned function instead of hiding the SDL window or discarding host frames.
     * fn_0043e940 is cdecl: it pops only its return address; each caller removes the one
     * argument. */
    if (loading_data) {
        R(ESP) += 4;
        return;
    }
    lf2_jit_call_original(LF2_Loading_Present);
}
