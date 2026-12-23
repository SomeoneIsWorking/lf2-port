#include "native_override.h"

#include "lf2_symbols.h"

#include <stddef.h>

/* The function's name in the symbol map, and the address its native C function is named after. */
#define LF2_NATIVE_OVERRIDES(X)                                                                                        \
    X(Object_ParseFrames, 0040ef70)                                                                                    \
    X(Data_DecryptFile, 004148a0)                                                                                      \
    X(Data_DecryptFileTo, 00414a30)                                                                                    \
    X(Cheat_FunctionKeyLock, 00416e10)                                                                                 \
    X(Cheat_F6, 00416e60)                                                                                              \
    X(Cheat_F7, 00416eb0)                                                                                              \
    X(Cheat_F8, 00416f10)                                                                                              \
    X(Cheat_F9, 00416f60)                                                                                              \
    X(Sound_PanVolumeA, 00416fb0)                                                                                      \
    X(Sound_PanVolumeB, 00417090)                                                                                      \
    X(Input_GatherButtons, 00419a60)                                                                                   \
    X(World_Construct, 00419e40)                                                                                       \
    X(Background_DrawAltPass, 0041a050)                                                                                \
    X(Background_DrawLayers, 0041a250)                                                                                 \
    X(Stage_DrawObjects, 0041a5a0)                                                                                     \
    X(Hud_DrawStrip, 0041ae60)                                                                                         \
    X(Hud_DrawModeCaption, 0041b130)                                                                                   \
    X(Text_DrawString, 00423940)                                                                                       \
    X(Menu_DrawElement, 00423b00)                                                                                      \
    X(FrontEnd_Menu, 004246b0)                                                                                         \
    X(Ad_LoadSet, 0043c4a0)                                                                                            \
    X(Loading_Present, 0043e940)                                                                                       \
    X(Sprite_DrawClip, 0043f010)

#define DECLARE_OVERRIDE(name, address) void fn_##address(void);
LF2_NATIVE_OVERRIDES(DECLARE_OVERRIDE)
#undef DECLARE_OVERRIDE

typedef struct {
    uint32_t address;
    Lf2NativeOverride function;
} NativeOverrideEntry;

#define OVERRIDE_ENTRY(name, address) {LF2_##name, fn_##address},
static const NativeOverrideEntry OVERRIDES[] = {LF2_NATIVE_OVERRIDES(OVERRIDE_ENTRY)};
#undef OVERRIDE_ENTRY

Lf2NativeOverride lf2_native_override_find(uint32_t guest_address, uint32_t excluded_address)
{
    if (guest_address == excluded_address) return NULL;
    for (size_t index = 0; index < sizeof OVERRIDES / sizeof OVERRIDES[0]; ++index) {
        if (OVERRIDES[index].address == guest_address) return OVERRIDES[index].function;
    }
    return NULL;
}
