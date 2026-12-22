/* Named sprite looks: each is one chain in spritefilter.h's own spelling, so a preset can hold
 * nothing the menu's rows or the config file cannot. */
#ifndef LF2_SPRITE_PRESETS_H
#define LF2_SPRITE_PRESETS_H

#include "spritefilter.h"

typedef struct {
    const char *name;
    const char *spec;
} SpritePreset;

static const SpritePreset SPRITE_PRESETS[] = {
    {"Original", ""},          {"Smooth", "aa"},     {"Contour", "aa,inner"},   {"Outlined", "nearest:2,aa,outline:1"},
    {"Comic", "aa,outline:1"}, {"Soft", "linear:2"}, {"Chunky", "nearest:1/2"},
};
enum { SPRITE_PRESET_COUNT = (int)(sizeof SPRITE_PRESETS / sizeof *SPRITE_PRESETS) };

/* The preset whose look `chain` is, or -1 for a mix of the player's own. */
static inline int sprite_preset_index(const SpriteChain *chain)
{
    char spec[128];
    spritechain_format(chain, spec, sizeof spec);
    for (int i = 0; i < SPRITE_PRESET_COUNT; i++)
        if (strcmp(spec, SPRITE_PRESETS[i].spec) == 0) return i;
    return -1;
}

/* The place `direction` steps from `at` through the presets, with the player's own mix, when there
 * is one, as the place after the last: SPRITE_PRESET_COUNT. */
static inline int sprite_preset_step(int at, int direction, int has_custom)
{
    const int places = SPRITE_PRESET_COUNT + (has_custom ? 1 : 0);
    return (at + direction + places) % places;
}

#endif
