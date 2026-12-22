/* Shared control artwork, embedded by CMake from port-assets.
 *
 * This module is the one authority for resolving and rasterising those assets. The in-game
 * indicators and RmlUi both consume it, so neither owns a second SVG-name table or decoder.
 */
#ifndef LF2_DEVICE_ASSETS_H
#define LF2_DEVICE_ASSETS_H

struct SDL_Surface;

#ifdef __cplusplus
extern "C" {
#endif

typedef enum DeviceAsset {
    DEVICE_ASSET_INVALID = -1,
    DEVICE_ASSET_KEYBOARD,
    DEVICE_ASSET_GAMEPAD,
    DEVICE_ASSET_KEY_CAP,
    DEVICE_ASSET_KEY_CAP_WIDE,
    DEVICE_ASSET_FACE_A,
    DEVICE_ASSET_FACE_B,
    DEVICE_ASSET_FACE_X,
    DEVICE_ASSET_FACE_Y,
    DEVICE_ASSET_LB,
    DEVICE_ASSET_RB,
    DEVICE_ASSET_LS,
    DEVICE_ASSET_RS,
    DEVICE_ASSET_BACK,
    DEVICE_ASSET_START,
    DEVICE_ASSET_DPAD_UP,
    DEVICE_ASSET_DPAD_DOWN,
    DEVICE_ASSET_DPAD_LEFT,
    DEVICE_ASSET_DPAD_RIGHT,
    DEVICE_ASSET_COUNT
} DeviceAsset;

/* `source` ends in an asset's file name, as device_asset_source spells it. */
DeviceAsset device_asset_from_source(const char *source);
const char *device_asset_source(DeviceAsset asset);

/* The picture of an SDL_GamepadButton, or DEVICE_ASSET_INVALID when the set has none. */
DeviceAsset device_asset_for_pad_button(int button);

/* Width over height of the asset's canvas. */
float device_asset_aspect(DeviceAsset asset);

/* Returns a newly owned ARGB8888 surface. Zero width/height preserves the SVG's intrinsic
 * size; otherwise it is rasterised into exactly the requested pixel dimensions. */
struct SDL_Surface *device_asset_rasterize(DeviceAsset asset, int width, int height);

#ifdef __cplusplus
}
#endif

#endif
