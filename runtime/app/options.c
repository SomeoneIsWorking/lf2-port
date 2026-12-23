/* See options.h for what this is and why the env vars are initial values rather than the
 * mechanism. */
#include "lf2_log.h"
#include "environment.h"
#include "options.h"

#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "launcher.h"

/* -1 until first read, so the env pin is consulted exactly once and the menu owns the value
 * from then on. */
static int renderer = -1, lighting = -1, touch_controls = -1, fullscreen = -1;

static int pinned_off(const char *v)
{
    return v && (strcmp(v, "off") == 0 || strcmp(v, "0") == 0);
}

int opt_renderer_engine(void)
{
    if (renderer < 0) {
        const char *v = lf2_environment_get(LF2_ENV_ENGINE);
        if (v && *v) {
            /* The env pin is the test arm, and it wins outright (tools/routes pin it). */
            renderer = strcmp(v, "0") != 0;
        } else {
            const char *c = config_get("renderer");
            if (c) renderer = strcmp(c, "classic") != 0;
            else
                renderer = 1; /* the default moved to the engine when the effects became
                               * engine-only (issue #69): a classic default would have
                               * been a default with no shading. */
        }
    }
    return renderer;
}

void opt_set_renderer_engine(int on)
{
    renderer = on != 0;
}

int opt_lighting(void)
{
    if (lighting < 0) {
        const char *v = lf2_environment_get(LF2_ENV_HD2D);
        if (v && *v) lighting = pinned_off(v) ? 0 : 1;
        else {
            const char *c = config_get("lighting");
            lighting = c ? strcmp(c, "off") != 0 : 1;
        }
    }
    return lighting;
}

void opt_set_lighting(int on)
{
    lighting = on != 0;
}

int opt_touch_controls(void)
{
    if (touch_controls < 0) {
        const char *configured = config_get("touch_controls");
        touch_controls = !configured || strcmp(configured, "off") != 0;
    }
    return touch_controls;
}

void opt_set_touch_controls(int on)
{
    touch_controls = on != 0;
}

int opt_fullscreen(void)
{
    if (fullscreen < 0) {
        const char *v = lf2_environment_get(LF2_ENV_WINDOW);
        if (v && *v) fullscreen = strcmp(v, "fullscreen") == 0;
        else if (launcher_big_picture()) fullscreen = 1;
        else {
            const char *c = config_get("fullscreen");
            fullscreen = c && strcmp(c, "on") == 0;
        }
    }
    return fullscreen;
}

void opt_set_fullscreen(int on)
{
    fullscreen = on != 0;
}

/* The light intensity is a plain float once its pin has been resolved, so it lives in one
 * static rather than the -1-means-unread pattern of the ints above. */
static float value_light_intensity = -1.0f;

float opt_light_intensity(void)
{
    if (value_light_intensity < 0.0f) {
        const char *v = lf2_environment_get(LF2_ENV_HD2D_KEY);
        const char *c = v && *v ? v : config_get("light_intensity");
        value_light_intensity = c && *c ? strtof(c, NULL) : 1.48f;
        /* Written so that a file saying "nan" falls back too. */
        if (!(value_light_intensity > 0.0f && value_light_intensity <= 8.0f)) value_light_intensity = 1.48f;
    }
    return value_light_intensity;
}

void opt_set_light_intensity(float v)
{
    if (v < 0.05f) v = 0.05f;
    if (v > 8.0f) v = 8.0f;
    value_light_intensity = v;
}

/* The sampling chain follows the same shape as the renderer's pins: the environment wins once,
 * then the config file, then the default -- which is the empty chain, the original picture. */
static SpriteChain chain;
static int chain_read;

const SpriteChain *opt_sprite_chain(void)
{
    if (!chain_read) {
        chain_read = 1;
        spritechain_clear(&chain);
        const char *v = lf2_environment_get(LF2_ENV_SPRITE_PASSES);
        const char *spec = v && *v ? v : config_get("sprite_passes");
        char err[128];
        if (spec && !spritechain_parse(spec, &chain, err, sizeof err)) {
            lf2_log_writef(LF2_LOG_INFO, "options", "sprite passes: %s in \"%s\"; no sampling chain is in effect\n",
                           err, spec);
            spritechain_clear(&chain);
        }
    }
    return &chain;
}

void opt_set_sprite_chain(const SpriteChain *c)
{
    chain_read = 1;
    chain = *c;
}

const char *opt_lobby_server(void)
{
    return config_get("lobby_server");
}

int opt_nostr_lobbies(void)
{
    const char *configured = config_get("nostr_lobbies");
    return !configured || strcmp(configured, "off") != 0;
}

const char *opt_nostr_relays(void)
{
    return config_get("nostr_relays");
}

int opt_online_listed(void)
{
    const char *configured = config_get("online_listed");
    return configured && strcmp(configured, "on") == 0;
}

void opt_set_online_listed(int on)
{
    (void)config_set("online_listed", on ? "on" : "off");
}

int opt_update_check(void)
{
    const char *configured = config_get("update_check");
    return !configured || strcmp(configured, "off") != 0;
}

void opt_set_update_check(int on)
{
    (void)config_set("update_check", on ? "on" : "off");
}
