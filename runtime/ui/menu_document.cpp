#include "menu_document.h"

extern "C" {
#include "bindings.h"
#include "cheats.h"
}
#include "spritefilter.h"

#ifdef LF2_ONLINE
#include "online_ui.h"
#endif
#ifdef LF2_SELF_UPDATE
#include "update_ui.h"
#endif

#include <cstddef>

extern "C" {
extern const unsigned char lf2_menu_rcss[];
extern const unsigned int lf2_menu_rcss_len;
}

namespace lf2::ui {
namespace {

std::string attribute(const char *name, const std::string &value)
{
    return value.empty() ? std::string{} : std::string{" "} + name + "=\"" + value + "\"";
}

/* A flex box lays out elements only, so text in one needs an element of its own. */
std::string text(const std::string &content)
{
    return "<span>" + content + "</span>";
}

std::string slider(const std::string &label, const std::string &setting, const std::string &range,
                   const std::string &unit, const std::string &help)
{
    return "<row nav=\"row\" class=\"field\"" + attribute("setting", setting) + attribute("help", help) + "><name>" +
           label + "</name><well><input type=\"range\" " + range + " data-value=\"" + setting +
           "\"/><value class=\"number\">{{" + setting + "}}" + unit + "</value></well></row>";
}

std::string cell(const std::string &classes, const std::string &content, const std::string &click,
                 const std::string &help)
{
    return "<cell nav=\"cell\"" + attribute("class", classes) + attribute("help", help) +
           attribute("data-event-click", click) + ">" + content + "</cell>";
}

std::string on_off(const std::string &variable)
{
    return "{{" + variable + " ? 'On' : 'Off'}}";
}

std::string first_page()
{
    std::string rows = menu_choice("Continue", "continue", "close", {}, "Back to the game.");
    rows += menu_choice("Drop out", "drop-out", "drop_out", "can_drop && local_play",
                        "This player leaves the match; the others play on.");
    rows += menu_choice("Leave match", "leave-match", "leave_match", "in_match && local_play", "End this match.");
    rows += menu_open_choice("Settings", "settings", {}, "Display, lighting, sprites and controls.");
    rows += menu_open_choice("Cheats", "cheats", "local_play", "Secret fighters, and tricks for a match.");
#ifdef LF2_ONLINE
    rows += menu_open_choice("Play online", "online", {}, "Host a game, or join a friend's.");
#endif
#ifdef LF2_SELF_UPDATE
    rows += UpdatePage::opener();
#else
    rows += menu_choice("Check for updates", "check-updates", "update", "updates", "Look for a newer version.");
#endif
    rows += menu_choice("Quit game", "quit-game", "quit", "quit_supported", "Close Little Fighter 2.");
    return rows;
}

std::string settings_page()
{
    return menu_open_choice("Display", "display", {}, "Fullscreen, and which renderer draws the game.") +
           menu_open_choice("Lighting", "lighting", {}, "The light that shades the fighters and casts their shadows.") +
           menu_open_choice("Sprites", "sprites", {}, "How the fighters' pixels are enlarged and outlined.") +
           menu_open_choice("Controls", "controls", {}, "Keys, controller buttons and the touch controls.");
}

std::string display_page()
{
    return menu_setting("Fullscreen", "fullscreen", on_off("fullscreen"),
                        "Fill the whole screen. Alt+Enter switches it at any time.") +
           menu_setting("Native renderer", "engine", on_off("engine"),
                        "Draw with the port's own renderer. Off uses the plain one, without lighting.");
}

std::string lighting_page()
{
    return menu_setting("Shading and shadows", "lighting", on_off("lighting"),
                        "Shade the fighters and cast their shadows on the ground.") +
           slider("Angle", "light_angle", "min=\"-180\" max=\"180\" step=\"5\"", "°", "Where the light comes from.") +
           slider("Height", "light_height", "min=\"5\" max=\"85\" step=\"5\"", "°",
                  "How high the light stands. A low light casts long shadows.") +
           slider("Intensity", "light_pct", "min=\"25\" max=\"300\" step=\"1\"", "%", "How strong the light is.");
}

/* One row per pass the chain may hold: the cap belongs to spritefilter.h. */
std::string sprites_page()
{
    std::string rows =
        menu_setting("Preset", "sprite_preset", "{{sprite_preset}}",
                     "A ready-made look for the sprites. Change anything below it to make your own.") +
        menu_setting("Edge smoothing", "aa", on_off("aa"), "Smooth the stepped edges of the sprites.") +
        menu_setting("Inner contour", "inner", on_off("inner"), "Darken the inside edge of each sprite.") +
        menu_setting("Outline", "outline", "{{outline_name}}", "Draw a dark line around each sprite.");
    for (int i = 0; i < SPRITE_PASS_MAX; ++i) {
        const std::string n = std::to_string(i);
        rows += "<row class=\"field cells\" data-if=\"pass_count > " + n + "\"><name>Pass " + std::to_string(i + 1) +
                "</name>" +
                cell({}, text("{{pass_kind" + n + "}}"), "cycle_pass_kind('" + n + "')",
                     "How this pass enlarges the sprite.") +
                cell("narrow", text("{{pass_factor" + n + "}}"), "cycle_pass_factor('" + n + "')",
                     "How much this pass enlarges or reduces the sprite.") +
                cell({}, text("Remove"), "remove_pass('" + n + "')", "Take this pass out.") + "</row>";
    }
    return rows + menu_action("Scaling passes", "add-pass", "Add", "add_pass",
                              "Passes resample the sprites one after another. With none, the pixels stay as drawn.",
                              "pass_count < pass_max");
}

std::string controls_page()
{
    static const char *const LABEL[B_N] = {"Up", "Down", "Left", "Right", "Attack", "Jump", "Defend"};
    std::string rows = "<row class=\"field cells columns-head\"><name></name>"
                       "<cell><img src=\"device_keyboard.svg\"/></cell><cell><img src=\"device_gamepad.svg\"/></cell>"
                       "</row>";
    for (int b = 0; b < B_N; ++b) {
        const std::string id = binding_action_id(b);
        const std::string glyph = "pad_glyph_" + id;
        rows.append("<row class=\"field cells\"><name>").append(LABEL[b]).append("</name>");
        rows.append(
            cell({}, text("{{key_" + id + "}}"), "capture_key('" + id + "')", "Choose this, then press the new key."));
        std::string pad = "<img data-if=\"";
        pad.append(glyph).append(" != ''\" data-attr-src=\"").append(glyph).append("\"/><span data-if=\"");
        pad.append(glyph).append(" == ''\">{{pad_").append(id).append("}}</span>");
        rows.append(cell({}, pad, "capture_pad('" + id + "')", "Choose this, then press the new controller button."));
        rows.append("</row>");
    }
    return rows + menu_setting("Touch controls", "touch_controls", on_off("touch_controls"),
                               "Show buttons on a touch screen. They hide while a controller is connected.");
}

std::string cheats_page()
{
    size_t count = 0;
    const CheatDescriptor *descriptors = cheats_descriptors(&count);
    std::string rows;
    for (size_t i = 0; i < count; ++i) {
        const CheatDescriptor &entry = descriptors[i];
        rows += menu_action(entry.label, std::string{"cheat-"} + entry.id, entry.key,
                            std::string{"activate_cheat('"} + entry.id + "')", entry.detail,
                            entry.match_only ? "in_match" : "");
    }
    return rows + "<div class=\"note\" data-if=\"!in_match\">The other cheats work during a match.</div>";
}

/* A button prompt: the control's picture, or a key cap carrying the key's name. */
std::string prompt(const std::string &name)
{
    return "<cap data-if=\"" + name + "_glyph != ''\" data-class-wide=\"" + name + "_wide\"><img data-attr-src=\"" +
           name + "_glyph\"/><letter>{{" + name + "_letter}}</letter></cap>";
}

std::string hints()
{
    return "<hints><hint data-if=\"!pointer\">" + prompt("select") +
           "<span class=\"means\">Select</span></hint>"
           "<hint data-if=\"can_step && !pointer\"><span>◄ ►</span><span class=\"means\">Change</span></hint>"
           "<hint class=\"press\" data-event-click=\"back\">" +
           prompt("back") + "<span class=\"means\">{{page == 'menu' ? 'Close' : 'Back'}}</span></hint></hints>";
}

} // namespace

std::string menu_pane(const std::string &id, const std::string &rows)
{
    return "<pane data-if=\"page == '" + id + "'\">" + rows + "</pane>";
}

std::string menu_choice(const std::string &label, const std::string &id, const std::string &click,
                        const std::string &condition, const std::string &help)
{
    return "<row nav=\"row\" class=\"choice\"" + attribute("id", id) + attribute("data-if", condition) +
           attribute("help", help) + attribute("data-event-click", click) + "><value>" + label + "</value></row>";
}

std::string menu_open_choice(const std::string &label, const std::string &id, const std::string &condition,
                             const std::string &help)
{
    return menu_choice(label, "open-" + id, "show_page('" + id + "')", condition, help);
}

std::string menu_setting(const std::string &label, const std::string &setting, const std::string &value,
                         const std::string &help)
{
    const std::string step = "step_setting('" + setting + "', ";
    return "<row nav=\"row\" class=\"field\"" + attribute("setting", setting) + attribute("help", help) +
           attribute("data-event-click", step + "1)") + "><name>" + label + "</name><well><arrow" +
           attribute("data-event-click", step + "-1)") + ">◄</arrow><value>" + value + "</value><arrow" +
           attribute("data-event-click", step + "1)") + ">►</arrow></well></row>";
}

std::string menu_action(const std::string &label, const std::string &id, const std::string &value,
                        const std::string &click, const std::string &help, const std::string &condition)
{
    return "<row nav=\"row\" class=\"field\"" + attribute("id", id) + attribute("data-if", condition) +
           attribute("help", help) + attribute("data-event-click", click) + "><name>" + label + "</name><well><value>" +
           value + "</value></well></row>";
}

std::string menu_document()
{
    std::string document = "<rml><head><style>";
    document.append(reinterpret_cast<const char *>(lf2_menu_rcss), lf2_menu_rcss_len);
    document += "</style></head><body data-model=\"settings\">"
                "<sheet data-class-popup=\"page == 'menu' && in_match\" "
                "data-class-previewing=\"previewing\"><heading>{{title}}<span "
                "class=\"parent\" "
                "data-if=\"parent_title != ''\"> ({{parent_title}})</span></heading>"
                "<columns><aside><face><img data-attr-src=\"portrait\"/></face>"
                "<div class=\"help\">{{help}}</div></aside>";
    document += menu_pane("menu", first_page()) + menu_pane("settings", settings_page()) +
                menu_pane("display", display_page()) + menu_pane("lighting", lighting_page()) +
                menu_pane("sprites", sprites_page()) + menu_pane("controls", controls_page()) +
                menu_pane("cheats", cheats_page());
#ifdef LF2_ONLINE
    document += OnlinePage::markup();
#endif
#ifdef LF2_SELF_UPDATE
    document += UpdatePage::markup();
#endif
    document += "</columns><div class=\"help short-help\" data-if=\"help != ''\">{{help}}</div></sheet>" + hints() +
                "</body></rml>";
    return document;
}

} // namespace lf2::ui
