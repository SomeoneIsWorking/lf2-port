/* Native orchestration for the guest's two one-shot initialization branches. */
#ifndef LF2_STARTUP_INIT_H
#define LF2_STARTUP_INIT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum StartupInitStep {
    STARTUP_INIT_WINDOW = 1,
    STARTUP_INIT_AD_TABLES,
    STARTUP_INIT_INPUT_AND_SOUND,
    STARTUP_INIT_LOCAL_PLAYERS,
    STARTUP_INIT_FRONTEND_RESOURCES,
    STARTUP_INIT_FRONTEND_CONTROLS,
    STARTUP_INIT_TRANSIENT_SERVICES,
    STARTUP_INIT_SOUND_EFFECTS,
    STARTUP_INIT_OBJECT_REGISTRY,
    STARTUP_INIT_OBJECT_POOL,
    STARTUP_INIT_PLAYER_SLOTS,
    STARTUP_INIT_GAMEPLAY_RESOURCES,
    STARTUP_INIT_STEP_COUNT
};

void startup_init_step_begin(enum StartupInitStep step, const char *name);
void startup_init_step_done(enum StartupInitStep step, const char *name);
void startup_init_ready(void);

void startup_frontend_initialise(void);
/* This player's keys, names and details from data/control.txt into the game. */
void startup_frontend_load_controls(void);
/* The same words with nobody's in them, for a session: both players' games must hold the same, and
 * a session's buttons do not go through the key table. */
void startup_frontend_clear_controls(void);
void startup_world_initialise(uint32_t world, uint32_t frame_surface);

#ifdef __cplusplus
}
#endif

#endif
