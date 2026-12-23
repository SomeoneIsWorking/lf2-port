/* The port menu (issue #70, plan 0137). See rmlui.h for what this is and why it is C++.
 *
 * This file binds the menu to its owners: it reads and writes the options, bindings and cheats
 * and runs the document's lifetime. menu_document.cpp holds the pages, menu.rcss their look, and
 * menu_navigation.cpp the open page and its focus. Style and font are compiled in, so the menu
 * has no asset path to find and no font the host happened to install.
 *
 * RMLUI_SDL_VERSION_MAJOR is set by CMakeLists.txt (third-party/RmlUi/Backends expects it).
 */
#include "lf2_log.h"
#include "environment.h"
#include "rmlui.h"

#include <RmlUi/Core.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <SDL3/SDL.h>

#include "RmlUi_Platform_SDL.h"
#include "device_assets.h"
#include "menu_document.h"
#include "menu_navigation.h"
#include "rmlui_backend.h"
#include "rmlui_input.h"
#include "rmlui_lifecycle.h"
#include "rmlui_system.h"
#include "update.h"

extern "C" {
#include "config.h"
#include "bindings.h"
#include "cheats.h"
#include "gamepad.h"
#include "hd2d.h"
#include "hostwin.h"
#include "keyboard.h"
#include "options.h"
#include "sprite_presets.h"
}

#ifdef LF2_ONLINE
#include "online_ui.h"
#endif
#ifdef LF2_SELF_UPDATE
#include "update_ui.h"
#endif

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

/* The menu's font face, compiled in by CMakeLists.txt. */
extern "C" {
extern const unsigned char lf2_font_label[];
extern const unsigned int lf2_font_label_len;
extern const unsigned char lf2_font_choice[];
extern const unsigned int lf2_font_choice_len;
extern const unsigned char lf2_font_title[];
extern const unsigned int lf2_font_title_len;
extern const unsigned char lf2_font_sans[];
extern const unsigned int lf2_font_sans_len;
extern const unsigned char lf2_font_fallback[];
extern const unsigned int lf2_font_fallback_len;
}

using lf2::ui::menu_focused;
using lf2::ui::menu_page;

static SDL_Renderer *g_R = nullptr;
static SDL_Window *g_W = nullptr;
static RmlUiRenderBackend *g_render = nullptr;
static Rml::Context *g_ctx = nullptr;
static Rml::ElementDocument *g_doc = nullptr;
static lf2::ui::MenuNavigation g_navigation;
static RmlUiLifecycle g_lifecycle;
static int g_key_capture = -1;
static int g_pad_capture = -1;
static bool g_pad_capture_armed;
static bool g_dispatching_pad;
static long g_open_count;
static long g_render_frames;
static int g_metrics_reported;
#ifdef LF2_ONLINE
static lf2::ui::OnlinePage g_online;
#endif
#ifdef LF2_SELF_UPDATE
static lf2::ui::UpdatePage g_update;
#endif

/* The menu document writes ids, settings and help as text; a value of any other type reads empty. */
static const Rml::String &text_of(const Rml::Variant *value)
{
    static const Rml::String none;
    return value && value->GetType() == Rml::Variant::STRING ? value->GetReference<Rml::String>() : none;
}

static const Rml::String &text_argument(const Rml::VariantList &args)
{
    return text_of(args.empty() ? nullptr : args.data());
}

static const Rml::String &text_attribute(const Rml::Element *element, const char *name)
{
    return text_of(element ? element->GetAttribute(name) : nullptr);
}

static Rml::DataModelHandle &data_model()
{
    static Rml::DataModelHandle value;
    return value;
}

static float content_scale()
{
    const float scale = SDL_GetWindowDisplayScale(g_W);
    if (scale > 0.0f) return scale;
    static bool reported;
    if (!reported) {
        reported = true;
        lf2_log_writef(LF2_LOG_INFO, "settings_ui",
                       "rmlui: SDL_GetWindowDisplayScale failed: %s; using 1.0 for UI layout\n", SDL_GetError());
    }
    return 1.0f;
}

/* Output pixels per dp. The game's 794x550 screen grows with the window, and the menu grows with
 * it, so it always looks like one of the game's own. The display's content scale is the floor:
 * a phone's rows stay large enough to touch. */
static float menu_scale(int output_w, int output_h)
{
    const float fitted = std::min(static_cast<float>(output_w) / 794.0f, static_cast<float>(output_h) / 550.0f);
    return std::max(content_scale(), fitted);
}

/* A button prompt: the picture of the control, and the key's name when that is a blank cap. */
struct Prompt {
    Rml::String glyph;
    Rml::String letter;
    bool wide = false;
};

/* ---- the data model ----
 *
 * The options read and written through options.c (the renderer and character lighting read them
 * on the next live game frame, issue #69), the bindings as text and pictures over the config's
 * real ones, and what the open page shows about itself. */
static struct {
    bool engine;
    bool fullscreen;
    bool lighting;
    bool touch_controls;
    bool in_match;
    bool can_drop;
    bool updates;
    bool quit_supported;
    bool local_play; /* the guest's state is this player's alone: no online session */
    int light_angle;
    int light_height;
    int light_pct; /* key-light strength as a percentage of a flat key (#111) */
    /* THE SAMPLING CHAIN BEING EDITED (#112). The menu owns a whole SpriteChain and hands it
     * to options.c on every live update, so the rules about what a chain may hold stay in
     * spritefilter.h -- the rows below only ask it to step a value and re-read the labels. */
    SpriteChain chain;
    SpriteChain custom_chain; /* the player's own mix, kept while presets are tried */
    bool has_custom = false;
    Rml::String sprite_preset;
    int pass_count;
    int pass_max;
    bool aa;
    bool inner;
    Rml::String page;
    Rml::String title;
    Rml::String parent_title;
    Rml::String portrait;
    bool previewing = false; /* the Sprites page shows the filtered sprite in the portrait's place */
    Rml::String help;
    bool can_step; /* the focused row has a value Left and Right change */
    bool pointer;  /* the player is using a mouse or a finger */
    Prompt select;
    Prompt back;
    Rml::String key_name[B_N];
    Rml::String pad_name[B_N];
    Rml::String pad_glyph[B_N]; /* empty when the button has no picture */
    Rml::String pass_kind[SPRITE_PASS_MAX];
    Rml::String pass_factor[SPRITE_PASS_MAX];
    Rml::String outline_name;
} M;

static void refresh_sprite_rows(void)
{
    const int preset = sprite_preset_index(&M.chain);
    if (preset < 0) {
        M.custom_chain = M.chain;
        M.has_custom = true;
    }
    M.sprite_preset = preset < 0 ? "Custom" : SPRITE_PRESETS[preset].name;
    data_model().DirtyVariable("sprite_preset");
    M.pass_count = M.chain.count;
    M.pass_max = SPRITE_PASS_MAX;
    M.aa = M.chain.smooth != 0;
    M.inner = M.chain.inner != 0;
    for (int i = 0; i < SPRITE_PASS_MAX; i++) {
        char buf[16] = "";
        if (i < M.chain.count) spritechain_factor_label(&M.chain.pass[i], buf, sizeof buf);
        M.pass_kind[i] = i < M.chain.count ? spritechain_kind_label(&M.chain.pass[i]) : "";
        M.pass_factor[i] = buf;
        data_model().DirtyVariable("pass_kind" + std::to_string(i));
        data_model().DirtyVariable("pass_factor" + std::to_string(i));
    }
    M.outline_name = M.chain.outline ? std::to_string(M.chain.outline) + " px" : "Off";
    data_model().DirtyVariable("pass_count");
    data_model().DirtyVariable("aa");
    data_model().DirtyVariable("inner");
    data_model().DirtyVariable("outline_name");
}

static int button_from_id(const Rml::String &s)
{
    for (int b = 0; b < B_N; b++)
        if (s == binding_action_id(b)) return b;
    return -1;
}

static void refresh_key_name(int b)
{
    M.key_name[b] = binding_key_name(binding_key_vk(b));
    data_model().DirtyVariable(std::string("key_") + binding_action_id(b));
}

static void refresh_pad_name(int b)
{
    M.pad_name[b] = binding_pad_name(binding_pad_button(b));
    M.pad_glyph[b] = device_asset_source(device_asset_for_pad_button(binding_pad_button(b)));
    data_model().DirtyVariable(std::string("pad_") + binding_action_id(b));
    data_model().DirtyVariable(std::string("pad_glyph_") + binding_action_id(b));
}

/* The row says what to do while it waits for a button, in place of the button's picture. */
static void show_pad_capture(int b, const char *text)
{
    M.pad_name[b] = text;
    M.pad_glyph[b].clear();
    data_model().DirtyVariable(std::string("pad_") + binding_action_id(b));
    data_model().DirtyVariable(std::string("pad_glyph_") + binding_action_id(b));
}

static void cancel_capture(void)
{
    const int key = g_key_capture, pad = g_pad_capture;
    g_key_capture = g_pad_capture = -1;
    if (key >= 0) refresh_key_name(key);
    if (pad >= 0) refresh_pad_name(pad);
}

template <typename T> static void set_variable(T &field, const T &value, const char *name)
{
    if (field == value) return;
    field = value;
    data_model().DirtyVariable(name);
}

static Prompt prompt_for(int action, RmlUiInputDevice device)
{
    Prompt prompt;
    if (device == RmlUiInputDevice::Pointer) return prompt;
    if (device == RmlUiInputDevice::Controller) {
        const SDL_GamepadButton button = binding_pad_button(action);
        prompt.glyph = device_asset_source(device_asset_for_pad_button(button));
        if (!prompt.glyph.empty()) return prompt;
        prompt.letter = binding_pad_name(button);
    } else {
        prompt.letter = binding_key_name(binding_key_vk(action));
    }
    prompt.wide = prompt.letter.size() > 1;
    prompt.glyph = device_asset_source(prompt.wide ? DEVICE_ASSET_KEY_CAP_WIDE : DEVICE_ASSET_KEY_CAP);
    return prompt;
}

static void set_prompt(Prompt &prompt, const Prompt &value, const std::string &name)
{
    set_variable(prompt.glyph, value.glyph, (name + "_glyph").c_str());
    set_variable(prompt.letter, value.letter, (name + "_letter").c_str());
    set_variable(prompt.wide, value.wide, (name + "_wide").c_str());
}

/* What the page shows about itself, its focused row and the device in use. */
static void refresh_page(void)
{
    const lf2::ui::MenuPage &page = g_navigation.page();
    if (M.page != page.id && lf2_environment_get(LF2_ENV_RMLUI_DEBUG))
        lf2_log_writef(LF2_LOG_INFO, "settings_ui", "rmlui page: %s\n", page.id);
    set_variable(M.page, Rml::String{page.id}, "page");
    set_variable(M.title, Rml::String{page.title}, "title");
    const bool nested = page.parent[0] != '\0' && menu_page(page.parent).parent[0] != '\0';
    set_variable(M.parent_title, Rml::String{nested ? menu_page(page.parent).title : ""}, "parent_title");
    const Rml::String face = page.fighter[0] ? "fighter/" + Rml::String{page.fighter} + "_f.bmp" : Rml::String{};
    set_variable(M.portrait, M.previewing ? Rml::String{lf2::ui::kSpritePreviewSource} : face, "portrait");

    const Rml::Element *focused = g_doc ? menu_focused(*g_doc) : nullptr;
    set_variable(M.help, text_attribute(focused, "help"), "help");
    set_variable(M.can_step, focused && focused->HasAttribute("setting"), "can_step");

    const RmlUiInputDevice device = rmlui_input_device();
    set_variable(M.pointer, device == RmlUiInputDevice::Pointer, "pointer");
    set_prompt(M.select, prompt_for(B_ATTACK, device), "select");
    set_prompt(M.back, prompt_for(B_JUMP, device), "back");
}

static void model_load(void)
{
    float angle = 0.0f, height = 0.0f;
    M.engine = opt_renderer_engine() != 0;
    M.fullscreen = opt_fullscreen() != 0;
    M.lighting = opt_lighting() != 0;
    M.touch_controls = opt_touch_controls() != 0;
    M.in_match = pause_menu_in_match() != 0;
    M.can_drop = pause_menu_can_drop() != 0;
    M.updates = update_by_system() != 0;
#ifdef __ANDROID__
    M.quit_supported = false;
#else
    M.quit_supported = true;
#endif
    M.local_play = hostwin_input_mode() == HOST_INPUT_LIVE;
    hd2d_light_angles(&angle, &height);
    M.light_angle = (int)(angle + (angle < 0.0f ? -0.5f : 0.5f));
    M.light_height = (int)std::lround(height);
    float intensity = 1.48f;
    hd2d_light_intensity(&intensity);
    M.light_pct = (int)std::lround(intensity * 100.0f);
    M.chain = *opt_sprite_chain();
    refresh_sprite_rows();
    for (int b = 0; b < B_N; b++) {
        refresh_key_name(b);
        refresh_pad_name(b);
    }
    data_model().DirtyAllVariables();
}

/* The booleans ride onto options.c live, every frame the screen is up. The keys are written
 * through config.c at rebind time (and config_save there); this persists the booleans too. */
static void model_store(void)
{
    opt_set_renderer_engine(M.engine);
    opt_set_fullscreen(M.fullscreen);
    opt_set_lighting(M.lighting);
    opt_set_touch_controls(M.touch_controls);
    opt_set_sprite_chain(&M.chain);
    char passes[128];
    spritechain_format(&M.chain, passes, sizeof passes);
    config_set("sprite_passes", passes);
    char buf[32];
    config_set("renderer", M.engine ? "engine" : "classic");
    config_set("fullscreen", M.fullscreen ? "on" : "off");
    config_set("lighting", M.lighting ? "on" : "off");
    config_set("touch_controls", M.touch_controls ? "on" : "off");
    snprintf(buf, sizeof buf, "%.2f", (double)((float)M.light_pct / 100.0f));
    config_set("light_intensity", buf);
    config_save();
}

static void model_store_live(void)
{
    opt_set_renderer_engine(M.engine);
    opt_set_fullscreen(M.fullscreen);
    opt_set_lighting(M.lighting);
    opt_set_touch_controls(M.touch_controls);
    hd2d_light_set_angles((float)M.light_angle, (float)M.light_height);
    opt_set_sprite_chain(&M.chain);
    /* The slider edits a percentage; the light wants the multiplier itself. */
    opt_set_light_intensity((float)M.light_pct / 100.0f);
}

static void activate_focused(bool controller)
{
    g_dispatching_pad = controller;
    if (Rml::Element *focused = g_ctx->GetFocusElement()) focused->Click();
    g_dispatching_pad = false;
}

static void show_page(const std::string &page)
{
    cancel_capture();
    g_navigation.show(page);
}

static void step_page(int direction)
{
    cancel_capture();
    g_navigation.step_page(direction);
}

/* Back leaves the page, and the first page leaves the menu. */
static void go_back()
{
    cancel_capture();
    if (!g_navigation.back()) pause_menu_close();
}

static void step_sprite_preset(int direction)
{
    const int preset = sprite_preset_index(&M.chain);
    const int next = sprite_preset_step(preset < 0 ? SPRITE_PRESET_COUNT : preset, direction, M.has_custom);
    if (next == SPRITE_PRESET_COUNT) M.chain = M.custom_chain;
    else spritechain_parse(SPRITE_PRESETS[next].spec, &M.chain, nullptr, 0);
}

/* Moves one value of the menu by one step. Each setting's limits are its owner's. */
static void step_setting(const std::string &setting, int direction)
{
    struct Toggle {
        const char *name;
        bool *value;
    };
    const Toggle toggles[] = {{"fullscreen", &M.fullscreen},
                              {"engine", &M.engine},
                              {"lighting", &M.lighting},
                              {"touch_controls", &M.touch_controls}};
    for (const Toggle &toggle : toggles) {
        if (setting != toggle.name) continue;
        *toggle.value = !*toggle.value;
        data_model().DirtyVariable(setting);
        return;
    }
    if (setting == "sprite_preset") step_sprite_preset(direction);
    else if (setting == "aa") M.chain.smooth = !M.chain.smooth;
    else if (setting == "inner") M.chain.inner = !M.chain.inner;
    else if (setting == "outline")
        M.chain.outline = (M.chain.outline + direction + SPRITE_OUTLINE_MAX + 1) % (SPRITE_OUTLINE_MAX + 1);
    else if (setting == "light_angle") {
        /* A full turn: past one end is the other. */
        M.light_angle += 5 * direction;
        if (M.light_angle > 180) M.light_angle -= 360;
        else if (M.light_angle < -180) M.light_angle += 360;
    } else if (setting == "light_height") M.light_height = std::clamp(M.light_height + 5 * direction, 5, 85);
    else if (setting == "light_pct") M.light_pct = std::clamp(M.light_pct + 5 * direction, 25, 300);
    refresh_sprite_rows();
    data_model().DirtyVariable(setting);
}

static void move_focus(int dx, int dy)
{
    if (!g_doc) return;
    if (dy != 0) {
        g_navigation.move_row(*g_doc, dy);
        return;
    }
    const Rml::Element *focused = menu_focused(*g_doc);
    const Rml::String setting = text_attribute(focused, "setting");
    if (!setting.empty()) step_setting(setting, dx);
    else g_navigation.move_cell(*g_doc, dx);
}

static void focus_hovered()
{
    g_navigation.focus_hovered(*g_ctx);
}

/* ---- the C API ---- */

/* The families menu.rcss names: the game's pixel lettering for labels, and the face its own values
 * are drawn in. The fallback covers arrows and other players' names. */
static void load_fonts()
{
    struct Face {
        const char *family;
        const unsigned char *bytes;
        unsigned int size;
        bool fallback;
    };
    const Face faces[] = {{"lf2label", lf2_font_label, lf2_font_label_len, false},
                          {"lf2choice", lf2_font_choice, lf2_font_choice_len, false},
                          {"lf2title", lf2_font_title, lf2_font_title_len, false},
                          {"lf2value", lf2_font_sans, lf2_font_sans_len, false},
                          {"lf2fallback", lf2_font_fallback, lf2_font_fallback_len, true}};
    for (const Face &face : faces) {
        Rml::LoadFontFace(Rml::Span<const Rml::byte>(face.bytes, face.size), face.family, Rml::Style::FontStyle::Normal,
                          Rml::Style::FontWeight::Auto, face.fallback);
    }
}

int rmlui_init(SDL_Renderer *r, SDL_Window *w)
{
    if (g_ctx) return 1;
    if (!r) return 0;
    g_R = r;
    g_W = w;
    rmlui_system_interface().SetWindow(w);
    g_render = new RmlUiRenderBackend(r);
    Rml::SetSystemInterface(&rmlui_system_interface());
    Rml::SetRenderInterface(g_render);
    if (!Rml::Initialise()) {
        lf2_log_writef(LF2_LOG_INFO, "settings_ui", "rmlui: Rml::Initialise failed\n");
        return 0;
    }
    load_fonts();

    g_ctx = Rml::CreateContext("settings", Rml::Vector2i(640, 480));
    if (!g_ctx) {
        lf2_log_writef(LF2_LOG_INFO, "settings_ui", "rmlui: CreateContext failed\n");
        return 0;
    }
    auto ctor = g_ctx->CreateDataModel("settings");
    if (!ctor) {
        lf2_log_writef(LF2_LOG_INFO, "settings_ui", "rmlui: CreateDataModel failed\n");
        return 0;
    }
    data_model() = ctor.GetModelHandle();
    ctor.Bind("engine", &M.engine);
    ctor.Bind("fullscreen", &M.fullscreen);
    ctor.Bind("lighting", &M.lighting);
    ctor.Bind("touch_controls", &M.touch_controls);
    ctor.Bind("in_match", &M.in_match);
    ctor.Bind("can_drop", &M.can_drop);
    ctor.Bind("updates", &M.updates);
    ctor.Bind("quit_supported", &M.quit_supported);
    ctor.Bind("local_play", &M.local_play);
#ifdef LF2_ONLINE
    g_online.bind(ctor);
#endif
#ifdef LF2_SELF_UPDATE
    g_update.bind(ctor);
#endif
    ctor.Bind("light_angle", &M.light_angle);
    ctor.Bind("light_height", &M.light_height);
    ctor.Bind("light_pct", &M.light_pct);
    ctor.Bind("pass_count", &M.pass_count);
    ctor.Bind("pass_max", &M.pass_max);
    ctor.Bind("aa", &M.aa);
    ctor.Bind("inner", &M.inner);
    ctor.Bind("outline_name", &M.outline_name);
    for (int i = 0; i < SPRITE_PASS_MAX; i++) {
        ctor.Bind("pass_kind" + std::to_string(i), &M.pass_kind[i]);
        ctor.Bind("pass_factor" + std::to_string(i), &M.pass_factor[i]);
    }
    ctor.Bind("page", &M.page);
    ctor.Bind("title", &M.title);
    ctor.Bind("parent_title", &M.parent_title);
    ctor.Bind("portrait", &M.portrait);
    ctor.Bind("sprite_preset", &M.sprite_preset);
    ctor.Bind("previewing", &M.previewing);
    ctor.Bind("help", &M.help);
    ctor.Bind("can_step", &M.can_step);
    ctor.Bind("pointer", &M.pointer);
    for (const auto &[name, prompt] : {std::pair{"select", &M.select}, std::pair{"back", &M.back}}) {
        ctor.Bind(std::string(name) + "_glyph", &prompt->glyph);
        ctor.Bind(std::string(name) + "_letter", &prompt->letter);
        ctor.Bind(std::string(name) + "_wide", &prompt->wide);
    }
    for (int b = 0; b < B_N; b++) {
        ctor.Bind(std::string("key_") + binding_action_id(b), &M.key_name[b]);
        ctor.Bind(std::string("pad_") + binding_action_id(b), &M.pad_name[b]);
        ctor.Bind(std::string("pad_glyph_") + binding_action_id(b), &M.pad_glyph[b]);
    }
    ctor.BindEventCallback("capture_key", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (args.empty()) return;
        const int b = button_from_id(text_argument(args));
        if (b < 0) return;
        cancel_capture();
        g_key_capture = b;
        M.key_name[b] = "Press a key";
        data_model().DirtyVariable(std::string("key_") + binding_action_id(b));
    });
    ctor.BindEventCallback("capture_pad", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (args.empty()) return;
        const int b = button_from_id(text_argument(args));
        if (b < 0) return;
        cancel_capture();
        g_pad_capture = b;
        g_pad_capture_armed = !g_dispatching_pad;
        rmlui_input_block_until_release();
        show_pad_capture(b, g_pad_capture_armed ? "Press a button" : "Let go first");
    });
    ctor.BindEventCallback("show_page", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (args.empty()) return;
        show_page(text_argument(args));
    });
    /* The arrows sit inside a row that steps forward when chosen, so the press must stop here. */
    ctor.BindEventCallback("step_setting", [](Rml::DataModelHandle, Rml::Event &event, const Rml::VariantList &args) {
        if (args.size() < 2) return;
        event.StopPropagation();
        step_setting(text_argument(args), args[1].Get<int>());
    });
    ctor.BindEventCallback("back", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { go_back(); });
    /* THE PASS ROWS. Every one of these steps a value and asks spritefilter.h to keep the
     * chain legal -- the menu holds no rule of its own, so a cap or a spelling can change in
     * one place and the menu follows. */
    ctor.BindEventCallback("cycle_pass_kind", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (args.empty()) return;
        spritechain_cycle_kind(&M.chain, args[0].Get<int>());
        refresh_sprite_rows();
    });
    ctor.BindEventCallback("cycle_pass_factor", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (args.empty()) return;
        const int i = args[0].Get<int>();
        if (i < 0 || i >= M.chain.count) return;
        spritechain_cycle_factor(&M.chain.pass[i]);
        refresh_sprite_rows();
    });
    ctor.BindEventCallback("remove_pass", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (args.empty()) return;
        spritechain_remove_pass(&M.chain, args[0].Get<int>());
        refresh_sprite_rows();
    });
    ctor.BindEventCallback("add_pass", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) {
        spritechain_add_pass(&M.chain);
        refresh_sprite_rows();
    });
    ctor.BindEventCallback("activate_cheat", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (args.empty()) return;
        CheatAction action;
        if (!cheats_action_from_id(text_argument(args).c_str(), &action)) return;
        size_t count = 0;
        const CheatDescriptor *descriptors = cheats_descriptors(&count);
        for (size_t i = 0; i < count; ++i)
            if (descriptors[i].action == action && descriptors[i].match_only && !M.in_match) return;
        pause_menu_close();
        if (!cheats_request(action))
            lf2_log_writef(LF2_LOG_INFO, "settings_ui", "cheat command: another function-key pulse is active\n");
    });
    ctor.BindEventCallback("close",
                           [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { pause_menu_close(); });
    ctor.BindEventCallback("drop_out",
                           [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { pause_menu_drop_out(); });
    ctor.BindEventCallback(
        "leave_match", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { pause_menu_leave_match(); });
    ctor.BindEventCallback("update",
                           [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { update_request(); });
    ctor.BindEventCallback(
        "quit", [](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { hostwin_request_quit(); });

    g_doc = g_ctx->LoadDocumentFromMemory(lf2::ui::menu_document(), "settings");
    if (!g_doc) {
        lf2_log_writef(LF2_LOG_INFO, "settings_ui", "rmlui: LoadDocumentFromMemory failed\n");
        return 0;
    }
    g_doc->Hide();
    model_load();
    return 1;
}

void rmlui_shutdown(void)
{
    const int shared_textures = g_render ? g_render->SharedDeviceTexturesLoaded() : 0;
    if (lf2_environment_get(LF2_ENV_RMLUI_DEBUG))
        lf2_log_writef(LF2_LOG_INFO, "settings_ui",
                       "rmlui: %ld settings open(s), %ld rendered frame(s), %d shared SVG "
                       "device texture(s) loaded\n",
                       g_open_count, g_render_frames, shared_textures);
    if (g_ctx) {
        Rml::Shutdown();
        g_ctx = nullptr;
    }
    g_doc = nullptr;
    delete g_render;
    g_render = nullptr;
    g_R = nullptr;
    g_W = nullptr;
    rmlui_lifecycle_init(&g_lifecycle);
    g_key_capture = g_pad_capture = -1;
    rmlui_input_reset();
    g_metrics_reported = 0;
    g_open_count = g_render_frames = 0;
}

int rmlui_active(void)
{
    return g_lifecycle.active;
}

void rmlui_open(void)
{
    if (!g_ctx) return;
    rmlui_lifecycle_open(&g_lifecycle);
    g_open_count++;
    g_key_capture = g_pad_capture = -1;
    rmlui_input_reset();
    if (gamepad_start_index() >= 0) rmlui_input_set_device(RmlUiInputDevice::Controller);
#ifdef __ANDROID__
    else if (!gamepad_any_connected()) rmlui_input_set_device(RmlUiInputDevice::Pointer);
#endif
    model_load();
    if (g_doc) {
        g_doc->Show();
        g_navigation.open();
        refresh_page();
    }
}

void rmlui_close(void)
{
    if (!g_lifecycle.active) return;
    rmlui_lifecycle_close(&g_lifecycle);
    g_key_capture = g_pad_capture = -1;
    model_store();
    if (g_doc) g_doc->Hide();
}

void rmlui_render(void)
{
    if (!g_ctx || !g_render) return;
    const unsigned frame = rmlui_lifecycle_frame_begin(&g_lifecycle);
    if (!frame) return;
    /* Values are stored immediately; the game keeps its ordinary update/draw/present path
     * behind this document, so renderer and lighting changes remain live. */
    model_store_live();
    const bool local_play = hostwin_input_mode() == HOST_INPUT_LIVE;
    if (M.local_play != local_play) {
        M.local_play = local_play;
        data_model().DirtyVariable("local_play");
        /* A session that starts under the menu takes the cheats and the updates away with the page they are on. */
        if (!local_play && (M.page == "cheats" || M.page == "updates")) show_page("menu");
    }
    /* The context follows the render output, so the panel stays centred however the window
     * is sized or resized. */
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(g_R, &ow, &oh);
    if (ow > 0 && oh > 0) {
        const Rml::Vector2i d = g_ctx->GetDimensions();
        if (d.x != ow || d.y != oh) g_ctx->SetDimensions(Rml::Vector2i(ow, oh));
    }
    const float scale = menu_scale(ow, oh);
    if (scale != g_ctx->GetDensityIndependentPixelRatio()) {
        g_ctx->SetDensityIndependentPixelRatio(scale);
        g_render->SetPixelsPerDp(scale);
    }

    const RmlUiInputCallbacks callbacks = {activate_focused, go_back, move_focus, step_page, focus_hovered};
    if (g_doc) rmlui_input_update(*g_ctx, callbacks);
    /* Cancel/Continue is allowed to close the document from rmlui_input_update.  That callback
     * invalidates this UI frame: updating or rendering it after Hide() produced the one-frame
     * close glitch from issue #94. */
    if (!rmlui_lifecycle_frame_continues(&g_lifecycle, frame)) return;
#ifdef LF2_ONLINE
    if (g_doc) g_online.update(data_model(), *g_doc, M.page);
#endif
#ifdef LF2_SELF_UPDATE
    g_update.update(data_model(), M.page);
#endif
    const bool sprites = std::string{g_navigation.page().id} == "sprites";
    set_variable(M.previewing, sprites && g_render->sprite_preview().draw(M.chain, scale), "previewing");
    /* The first update shows the open page's rows; the focus can only land on them after it, and
     * the page then describes the row it landed on. */
    refresh_page();
    g_ctx->Update();
    if (g_doc) g_navigation.settle(*g_doc);
    refresh_page();
    g_ctx->Update();
    if (!rmlui_lifecycle_frame_continues(&g_lifecycle, frame)) return;
    g_render_frames++;
    g_render->BeginFrame();
    if (!g_metrics_reported && lf2_environment_get(LF2_ENV_RMLUI_DEBUG)) {
        int window_w = 0, window_h = 0;
        int pixel_w = 0, pixel_h = 0;
        SDL_GetWindowSize(g_W, &window_w, &window_h);
        SDL_GetRenderOutputSize(g_R, &pixel_w, &pixel_h);
        lf2_log_writef(LF2_LOG_INFO, "settings_ui",
                       "rmlui metrics: %dx%d window points -> %dx%d drawable pixels, content scale "
                       "%.2f, body font %.1fpx\n",
                       window_w, window_h, pixel_w, pixel_h, static_cast<double>(content_scale()),
                       g_doc ? static_cast<double>(g_doc->GetComputedValues().font_size()) : 0.0);
        g_metrics_reported = 1;
    }
    g_ctx->Render();
    g_render->EndFrame();
}

int rmlui_event(SDL_Event *e)
{
    if (!g_ctx || !g_lifecycle.active) return 0;

    /* A rebind capture takes the next key, whichever it is. Escape cancels it. */
    if (e->type == SDL_EVENT_KEY_DOWN && g_key_capture >= 0) {
        const uint32_t vk = keyboard_vk_from_scancode(e->key.scancode);
        if (vk == 0x1B) {
            refresh_key_name(g_key_capture);
            g_key_capture = -1;
        } else if (vk != 0) {
            binding_set_key_vk(g_key_capture, vk);
            config_save();
            refresh_key_name(g_key_capture);
            g_key_capture = -1;
            rmlui_input_block_until_release();
        }
        return 1; /* the binding is ours, not the game's */
    }

    if (g_pad_capture >= 0 && (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP)) {
        if (e->type == SDL_EVENT_GAMEPAD_BUTTON_UP && !g_pad_capture_armed) {
            g_pad_capture_armed = true;
            show_pad_capture(g_pad_capture, "Press a button");
        } else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && g_pad_capture_armed) {
            binding_set_pad_button(g_pad_capture, (SDL_GamepadButton)e->gbutton.button);
            config_save();
            refresh_pad_name(g_pad_capture);
            g_pad_capture = -1;
            rmlui_input_block_until_release();
        }
        return 1;
    }

    /* Escape's physical state is the one toggle owned by pause_tick. Consume the SDL event,
     * but do not close here: closing during the pump and then edge-polling the same held key
     * would immediately reopen the document in the game update that follows. */
    if (e->type == SDL_EVENT_KEY_DOWN && e->key.scancode == SDL_SCANCODE_ESCAPE) {
        return 1;
    }

    if (rmlui_input_note_event(*e)) return 1;

    /* The pinned SDL backend predates SDL_EVENT_FINGER_CANCELED even though this RmlUi
     * revision has an explicit cancellation API. Forward it here so Android lifecycle
     * cancellation cannot leave a pressed element or captured touch behind. */
    if (e->type == SDL_EVENT_FINGER_CANCELED) {
        const Rml::Vector2i dimensions = g_ctx->GetDimensions();
        const Rml::Vector2f position = {
            e->tfinger.x * static_cast<float>(dimensions.x),
            e->tfinger.y * static_cast<float>(dimensions.y),
        };
        const Rml::TouchList touches = {Rml::Touch{static_cast<Rml::TouchId>(e->tfinger.fingerID), position}};
        g_ctx->ProcessTouchCancel(touches);
        return 1;
    }

    if (e->type == SDL_EVENT_FINGER_DOWN) rmlui_input_set_device(RmlUiInputDevice::Pointer);
    if (rmlui_input_pointer_event(*g_ctx, *g_R, *e)) return 1;

    SDL_Event copy = *e;
    RmlSDL::InputEventHandler(g_ctx, g_W, copy);
    /* An open menu keeps the pointer from the game: a finger let through would press whatever the
     * game has under the menu. RmlUi's own result only describes its document. Keys go on to the
     * host, which owns Alt+Enter and holds every other key back while the menu is open. */
    switch (e->type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION: return 1;
    default: return 0;
    }
}
