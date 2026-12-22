#ifndef LF2_UI_MENU_DOCUMENT_H
#define LF2_UI_MENU_DOCUMENT_H

#include <string>

/* The port menu's markup. Every page is built from the same few rows, so a page says what it
 * holds and this says how a row looks. Values and actions are bound by settings_ui.cpp. */
namespace lf2::ui {

/* A page's rows, shown while the menu is on `id`. */
std::string menu_pane(const std::string &id, const std::string &rows);

/* A centred line that opens or does something. `condition` is a data expression, empty for always. */
std::string menu_choice(const std::string &label, const std::string &id, const std::string &click,
                        const std::string &condition = {}, const std::string &help = {});

/* The choice that opens page `id`; going back returns the focus to it. */
std::string menu_open_choice(const std::string &label, const std::string &id, const std::string &condition = {},
                             const std::string &help = {});

/* A label and a value that Left, Right, Attack and the arrows step through step_setting. */
std::string menu_setting(const std::string &label, const std::string &setting, const std::string &value,
                         const std::string &help);

/* A label and a well that does one thing. `value` is markup, usually a {{binding}}. */
std::string menu_action(const std::string &label, const std::string &id, const std::string &value,
                        const std::string &click, const std::string &help, const std::string &condition = {});

/* The whole document, style included. */
std::string menu_document();

} // namespace lf2::ui

#endif
