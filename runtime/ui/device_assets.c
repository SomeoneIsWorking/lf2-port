#include "device_assets.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <stddef.h>
#include <string.h>

/* One row per asset: the enum name's tail, the CMake symbol, and the file name RmlUi asks for. */
#define DEVICE_ASSETS(X)                                                                                               \
    X(KEYBOARD, lf2_device_keyboard_svg, "device_keyboard.svg")                                                        \
    X(GAMEPAD, lf2_device_gamepad_svg, "device_gamepad.svg")                                                           \
    X(KEY_CAP, lf2_glyph_cap_svg, "key_cap.svg")                                                                       \
    X(KEY_CAP_WIDE, lf2_glyph_cap_wide_svg, "key_cap_wide.svg")                                                        \
    X(FACE_A, lf2_glyph_face_a_svg, "pad_face_a.svg")                                                                  \
    X(FACE_B, lf2_glyph_face_b_svg, "pad_face_b.svg")                                                                  \
    X(FACE_X, lf2_glyph_face_x_svg, "pad_face_x.svg")                                                                  \
    X(FACE_Y, lf2_glyph_face_y_svg, "pad_face_y.svg")                                                                  \
    X(LB, lf2_glyph_lb_svg, "pad_lb.svg")                                                                              \
    X(RB, lf2_glyph_rb_svg, "pad_rb.svg")                                                                              \
    X(LS, lf2_glyph_ls_svg, "pad_ls.svg")                                                                              \
    X(RS, lf2_glyph_rs_svg, "pad_rs.svg")                                                                              \
    X(BACK, lf2_glyph_back_svg, "pad_back.svg")                                                                        \
    X(START, lf2_glyph_start_svg, "pad_start.svg")                                                                     \
    X(DPAD_UP, lf2_glyph_dpad_up_svg, "pad_dpad_up.svg")                                                               \
    X(DPAD_DOWN, lf2_glyph_dpad_down_svg, "pad_dpad_down.svg")                                                         \
    X(DPAD_LEFT, lf2_glyph_dpad_left_svg, "pad_dpad_left.svg")                                                         \
    X(DPAD_RIGHT, lf2_glyph_dpad_right_svg, "pad_dpad_right.svg")

#define X(tail, symbol, file)                                                                                          \
    extern const unsigned char symbol[];                                                                               \
    extern const unsigned int symbol##_len;
DEVICE_ASSETS(X)
#undef X

static const struct {
    const char *file;
    const unsigned char *data;
    const unsigned int *size;
} ASSETS[DEVICE_ASSET_COUNT] = {
#define X(tail, symbol, name) [DEVICE_ASSET_##tail] = {name, symbol, &symbol##_len},
    DEVICE_ASSETS(X)
#undef X
};

static int has_suffix(const char *source, const char *suffix)
{
    const size_t source_n = strlen(source), suffix_n = strlen(suffix);
    return source_n >= suffix_n && strcmp(source + source_n - suffix_n, suffix) == 0;
}

DeviceAsset device_asset_from_source(const char *source)
{
    if (!source) return DEVICE_ASSET_INVALID;
    for (int i = 0; i < DEVICE_ASSET_COUNT; i++)
        if (has_suffix(source, ASSETS[i].file)) return (DeviceAsset)i;
    return DEVICE_ASSET_INVALID;
}

const char *device_asset_source(DeviceAsset asset)
{
    return asset >= 0 && asset < DEVICE_ASSET_COUNT ? ASSETS[asset].file : "";
}

DeviceAsset device_asset_for_pad_button(int button)
{
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return DEVICE_ASSET_FACE_A;
    case SDL_GAMEPAD_BUTTON_EAST: return DEVICE_ASSET_FACE_B;
    case SDL_GAMEPAD_BUTTON_WEST: return DEVICE_ASSET_FACE_X;
    case SDL_GAMEPAD_BUTTON_NORTH: return DEVICE_ASSET_FACE_Y;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return DEVICE_ASSET_LB;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return DEVICE_ASSET_RB;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return DEVICE_ASSET_LS;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return DEVICE_ASSET_RS;
    case SDL_GAMEPAD_BUTTON_BACK: return DEVICE_ASSET_BACK;
    case SDL_GAMEPAD_BUTTON_START: return DEVICE_ASSET_START;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return DEVICE_ASSET_DPAD_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return DEVICE_ASSET_DPAD_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return DEVICE_ASSET_DPAD_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return DEVICE_ASSET_DPAD_RIGHT;
    default: return DEVICE_ASSET_INVALID;
    }
}

float device_asset_aspect(DeviceAsset asset)
{
    return asset == DEVICE_ASSET_KEY_CAP_WIDE ? 120.0f / 72.0f : 1.0f;
}

SDL_Surface *device_asset_rasterize(DeviceAsset asset, int width, int height)
{
    if (asset < 0 || asset >= DEVICE_ASSET_COUNT) return NULL;

    SDL_IOStream *stream = SDL_IOFromConstMem(ASSETS[asset].data, *ASSETS[asset].size);
    /* Rasterize the vector at the requested resolution. Loading at the SVG's intrinsic 72px
     * size and then calling SDL_BlitSurfaceScaled only magnifies/reduces a bitmap; it throws
     * away the exact benefit of sharing SVG assets with the high-resolution renderer. */
    SDL_Surface *loaded = NULL;
    if (stream) {
        loaded = width > 0 && height > 0 ? IMG_LoadSizedSVG_IO(stream, width, height) : IMG_LoadSVG_IO(stream);
        SDL_CloseIO(stream);
    }
    if (!loaded) return NULL;

    SDL_Surface *argb = loaded->format == SDL_PIXELFORMAT_ARGB8888
                            ? loaded
                            : SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ARGB8888);
    if (argb != loaded) SDL_DestroySurface(loaded);
    if (!argb) return NULL;
    return argb;
}
