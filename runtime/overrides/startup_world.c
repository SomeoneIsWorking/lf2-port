#include "startup_init.h"
#include "lf2_symbols.h"

#include "guest.h"
#include "jit_executor.h"

#include <stddef.h>
#include <stdint.h>

enum { OBJECT_COUNT = 400 };

typedef struct {
    uint32_t sound_slot;
    uint32_t path;
} SoundSpec;

typedef struct {
    uint32_t slot;
    uint32_t name;
} GraphicSpec;

typedef struct {
    uint32_t x_value;
    uint32_t y_value;
} PlayerSeed;

static const SoundSpec STARTUP_SOUNDS[] = {
    {LF2_g_Sound_001, LF2_s_Sound_001}, {LF2_g_Sound_002, LF2_s_Sound_002}, {LF2_g_Sound_006, LF2_s_Sound_006},
    {LF2_g_Sound_010, LF2_s_Sound_010}, {LF2_g_Sound_011, LF2_s_Sound_011}, {LF2_g_Sound_004, LF2_s_Sound_004},
    {LF2_g_Sound_016, LF2_s_Sound_016}, {LF2_g_Sound_017, LF2_s_Sound_017}, {LF2_g_Sound_020, LF2_s_Sound_020},
    {LF2_g_Sound_021, LF2_s_Sound_021}, {LF2_g_Sound_025, LF2_s_Sound_025}, {LF2_g_Sound_032, LF2_s_Sound_032},
    {LF2_g_Sound_033, LF2_s_Sound_033}, {LF2_g_Sound_039, LF2_s_Sound_039}, {LF2_g_Sound_065, LF2_s_Sound_065},
    {LF2_g_Sound_066, LF2_s_Sound_066}, {LF2_g_Sound_068, LF2_s_Sound_068}, {LF2_g_Sound_085, LF2_s_Sound_085},
};

static const GraphicSpec GAMEPLAY_GRAPHICS[] = {
    {LF2_g_PauseSheet, LF2_s_PAUSE},              /* PAUSE */
    {LF2_g_DemoSheet, LF2_s_DEMO},                /* DEMO */
    {LF2_g_ScoreBoard1Sheet, LF2_s_SCORE_BOARD1}, /* SCORE_BOARD1 */
    {LF2_g_ScoreBoard2Sheet, LF2_s_SCORE_BOARD2}, /* SCORE_BOARD2 */
    {LF2_g_ScoreBoard3Sheet, LF2_s_SCORE_BOARD3}, /* SCORE_BOARD3 */
    {LF2_g_ScoreBoard4Sheet, LF2_s_SCORE_BOARD4}, /* SCORE_BOARD4 */
    {LF2_g_WinAliveSheet, LF2_s_WIN_ALIVE},       /* WIN_ALIVE */
    {LF2_g_WinDeadSheet, LF2_s_WIN_DEAD},         /* WIN_DEAD */
    {LF2_g_LoseDeadSheet, LF2_s_LOSE_DEAD},       /* LOSE_DEAD */
    {LF2_g_BarsSheet, LF2_s_BARS},                /* BARS */
};

static const PlayerSeed PLAYER_SEEDS[] = {
    {LF2_g_Double200, LF2_g_Double300},      /* 200, 0 */
    {LF2_g_Double210, LF2_g_Double300},      /* 210, 0 */
    {LF2_g_Double210, LF2_g_Double300},      /* 210, 0 */
    {LF2_g_Double210, LF2_g_Double300},      /* 210, 0 */
    {LF2_g_Double580, LF2_g_DoubleMinus200}, /* 580, -200 */
    {LF2_g_Double570, LF2_g_Double300},      /* 570, 0 */
    {LF2_g_Double580, LF2_g_DoubleMinus200}, /* 580, -200 */
    {LF2_g_Double570, LF2_g_Double300},      /* 570, 0 */
};

static uint32_t guest_allocate(uint32_t bytes, uint32_t return_address)
{
    PUSH32(bytes);
    PUSH32(return_address);
    lf2_jit_call(LF2_Heap_Alloc);
    R(ESP) += 4;
    return R(EAX);
}

static void object_reset(uint32_t object)
{
    R(ECX) = object;
    PUSH32(LF2_World_Update_AfterObjectReset);
    lf2_jit_call(LF2_Object_Reset);
}

static uint32_t graphic_create(uint32_t name)
{
    const uint32_t graphic = guest_allocate(LF2_Graphic_size, LF2_World_Update_AfterGraphicAlloc + 5);
    if (!graphic) return 0;
    PUSH32(0);
    PUSH32(name);
    PUSH32(0x40);
    R(ECX) = graphic;
    PUSH32(LF2_World_Update_AfterGraphicConstruct + 5);
    lf2_jit_call(LF2_Graphic_Construct);
    return R(EAX);
}

static void clear_runtime_tables(void)
{
    for (uint32_t i = 0; i < 400; ++i) ST32(LF2_g_PanASeen + 4 * i, 0);
    for (uint32_t i = 0; i < 80; ++i) ST32(LF2_g_PanBSeen + 4 * i, 0);
}

static void load_sound_effects(void)
{
    for (size_t i = 0; i < sizeof STARTUP_SOUNDS / sizeof STARTUP_SOUNDS[0]; ++i) {
        PUSH32(STARTUP_SOUNDS[i].path);
        R(ECX) = STARTUP_SOUNDS[i].sound_slot;
        PUSH32(LF2_World_Update_AfterSound0 + (uint32_t)(15 * i));
        lf2_jit_call(LF2_Sound_Load);
    }
    ST32(LF2_g_StartupSoundCount, (uint32_t)(sizeof STARTUP_SOUNDS / sizeof STARTUP_SOUNDS[0]));
}

static uint32_t create_registry(uint32_t frame_surface)
{
    const uint32_t allocation = guest_allocate(LF2_Registry_size, LF2_World_Update_AfterRegistryAlloc);
    if (!allocation) return 0;
    PUSH32(frame_surface);
    PUSH32(LF2_s_DataList); /* data\\data.txt */
    R(ECX) = allocation;
    PUSH32(LF2_World_Update_AfterRegistryConstruct);
    lf2_jit_call(LF2_Registry_Construct);
    return R(EAX);
}

static void initialise_object(uint32_t object, uint32_t data)
{
    object_reset(object);
    guest_store_f64(object + LF2_Object_x_double, guest_load_f64(LF2_g_Double200)); /* 200 */
    guest_store_f64(object + LF2_Object_y_double, 0.0);
    guest_store_f64(object + LF2_Object_z_double, guest_load_f64(LF2_g_Double300)); /* 300 */
    ST32(object + LF2_Object_data, data);
}

static void create_object_pool(uint32_t world, uint32_t data)
{
    for (uint32_t i = 0; i < OBJECT_COUNT; ++i) {
        const uint32_t object = guest_allocate(LF2_Object_size, LF2_World_Update_AfterObjectAlloc);
        if (object) initialise_object(object, data);
        ST32(world + LF2_World_objects + 4 * i, object);
        ST8(world + LF2_World_exists + i, 0);
    }
}

static void seed_player_slots(uint32_t world, uint32_t data)
{
    for (size_t i = 0; i < sizeof PLAYER_SEEDS / sizeof PLAYER_SEEDS[0]; ++i) {
        const uint32_t object = LD32(world + LF2_World_objects + 4 * i);
        object_reset(object);
        ST32(object + LF2_Object_data, data);
        ST32(object + LF2_Object_field_31c, LD32(data + LF2_ObjectData_field_90));
        guest_store_f64(object + LF2_Object_x_double, guest_load_f64(PLAYER_SEEDS[i].x_value));
        guest_store_f64(object + LF2_Object_y_double, guest_load_f64(PLAYER_SEEDS[i].y_value));
        guest_store_f64(object + LF2_Object_z_double, guest_load_f64(LF2_g_Double300)); /* 300 */
        ST8(world + LF2_World_exists + i, 1);
    }
}

static void create_gameplay_graphics(void)
{
    for (size_t i = 0; i < sizeof GAMEPLAY_GRAPHICS / sizeof GAMEPLAY_GRAPHICS[0]; ++i)
        ST32(GAMEPLAY_GRAPHICS[i].slot, graphic_create(GAMEPLAY_GRAPHICS[i].name));
}

void startup_world_initialise(uint32_t world, uint32_t frame_surface)
{
    clear_runtime_tables();

    startup_init_step_begin(STARTUP_INIT_SOUND_EFFECTS, "sound-effects");
    load_sound_effects();
    startup_init_step_done(STARTUP_INIT_SOUND_EFFECTS, "sound-effects");

    startup_init_step_begin(STARTUP_INIT_OBJECT_REGISTRY, "object-registry");
    const uint32_t registry = create_registry(frame_surface);
    ST32(world + LF2_World_registry, registry);
    const uint32_t data = LD32(registry);
    startup_init_step_done(STARTUP_INIT_OBJECT_REGISTRY, "object-registry");

    startup_init_step_begin(STARTUP_INIT_OBJECT_POOL, "object-pool");
    create_object_pool(world, data);
    startup_init_step_done(STARTUP_INIT_OBJECT_POOL, "object-pool");

    startup_init_step_begin(STARTUP_INIT_PLAYER_SLOTS, "player-slots");
    seed_player_slots(world, data);
    startup_init_step_done(STARTUP_INIT_PLAYER_SLOTS, "player-slots");

    startup_init_step_begin(STARTUP_INIT_GAMEPLAY_RESOURCES, "gameplay-resources");
    create_gameplay_graphics();
    ST32(LF2_g_WorldInitLatch, 0);
    startup_init_step_done(STARTUP_INIT_GAMEPLAY_RESOURCES, "gameplay-resources");
}
