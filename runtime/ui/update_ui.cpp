#include "update_ui.h"

#include "environment.h"
#include "lf2_log.h"
#include "menu_document.h"
#include "options.h"
#include "update.h"

#include <cmath>
#include <string_view>

namespace lf2::ui {
namespace {

using self_update::Status;
using self_update::Step;

// The notes are a glance at what is new; the release page has them whole.
constexpr std::size_t kNoteLines = 9;
constexpr std::size_t kNoteBytes = 600;

bool is_newer_known(const Status &status)
{
    return !status.newest.empty() && status.step != Step::Current && status.step != Step::Checking;
}

Rml::String status_text(const Status &status)
{
    const std::string own = update::own_version();
    switch (status.step) {
    case Step::Idle:
        return status.returned_from.empty()
                   ? "This is version " + own
                   : "Version " + status.returned_from + " did not start. Version " + own + " is back.";
    case Step::Checking: return "Looking for a newer version...";
    case Step::Current: return "Version " + own + " is the newest";
    case Step::Available:
        return status.installable ? "Version " + status.newest + " is out. This is version " + own + "."
                                  : "Version " + status.newest + " is out. " + status.not_installable;
    case Step::Downloading: return "Downloading version " + status.newest + "...";
    case Step::Preparing: return "Trying out version " + status.newest + "...";
    case Step::Ready: return "Version " + status.newest + " is ready";
    case Step::Failed: return (is_newer_known(status) ? "The update failed: " : "The check failed: ") + status.error;
    }
    return {};
}

Rml::String action_label(const Status &status)
{
    return is_newer_known(status) ? "Version " + status.newest : "Look for a newer version";
}

Rml::String action_text(const Status &status)
{
    switch (status.step) {
    case Step::Idle:
    case Step::Current: return "Check now";
    case Step::Checking: return "Checking...";
    case Step::Downloading: return std::to_string(std::lround(status.fraction * 100)) + "%";
    case Step::Preparing: return "Trying it out...";
    case Step::Ready: return "Restart into it";
    case Step::Available: return status.installable ? "Update" : "Open its page";
    case Step::Failed: return is_newer_known(status) && !status.installable ? "Open its page" : "Try again";
    }
    return {};
}

// Whole lines, as many as fit beside the rows.
Rml::String shortened(std::string_view notes)
{
    std::size_t end = 0;
    for (std::size_t lines = 0; lines < kNoteLines && end < notes.size(); ++lines) {
        const std::size_t line = notes.find('\n', end);
        const std::size_t next = line == std::string_view::npos ? notes.size() : line + 1;
        if (next > kNoteBytes && end > 0) {
            break;
        }
        end = next;
    }
    std::string_view kept = notes.substr(0, end);
    while (!kept.empty() && kept.back() == '\n') {
        kept.remove_suffix(1);
    }
    return Rml::String{kept} + (end < notes.size() ? "\n..." : "");
}

} // namespace

std::string UpdatePage::opener()
{
    return menu_open_choice("{{update_opener}}", "updates", "update_offered && !in_match && local_play",
                            "Look for a newer version of the port, and install it.");
}

std::string UpdatePage::markup()
{
    std::string rows = "<div class=\"status\">{{update_status}}</div>";
    rows += menu_action("{{update_label}}", "update-action", "{{update_action}}", "update_act",
                        "Nothing is downloaded or replaced until you choose it. Your settings and game files stay.");
    rows += menu_action("Check by itself", "update-automatic", "{{update_automatic ? 'On' : 'Off'}}",
                        "update_toggle_automatic", "Ask GitHub for a newer version when the game starts, once a day.");
    rows += "<div class=\"note lines\" data-if=\"update_notes != ''\">{{update_notes}}</div>";
    return menu_pane("updates", rows);
}

void UpdatePage::bind(Rml::DataModelConstructor &model)
{
    model.Bind("update_offered", &offered_);
    model.Bind("update_automatic", &automatic_);
    model.Bind("update_opener", &opener_);
    model.Bind("update_status", &status_);
    model.Bind("update_notes", &notes_);
    model.Bind("update_label", &label_);
    model.Bind("update_action", &action_);
    model.BindEventCallback("update_act",
                            [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { act(); });
    model.BindEventCallback("update_toggle_automatic",
                            [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) {
                                opt_set_update_check(automatic_ ? 0 : 1);
                            });
}

void UpdatePage::act()
{
    switch (step_) {
    case Step::Idle:
    case Step::Current: update::check_now(); break;
    case Step::Failed:
    case Step::Available:
        if (!found_) {
            update::check_now();
        } else if (installable_) {
            asked_ = true;
            update::install();
        } else {
            update::open_release_page();
        }
        break;
    case Step::Ready: update::restart(); break;
    case Step::Checking:
    case Step::Downloading:
    case Step::Preparing: break;
    }
}

void UpdatePage::update(Rml::DataModelHandle model, const Rml::String &page)
{
    const Status status = update::status();
    step_ = status.step;
    found_ = is_newer_known(status);
    installable_ = status.installable;
    // A player who went elsewhere while it was downloading is not thrown out of the game.
    asked_ = asked_ && page == "updates";
    if (asked_ && step_ == Step::Ready) {
        asked_ = false;
        update::restart();
    }

    const auto set = [&model](auto &field, const auto &value, const char *name) {
        if (field != value) {
            field = value;
            model.DirtyVariable(name);
        }
    };
    const Rml::String line = status_text(status);
    if (page == "updates" && status_ != line && lf2_environment_get(LF2_ENV_RMLUI_DEBUG)) {
        lf2_log_writef(LF2_LOG_INFO, "settings_ui", "rmlui updates: %s", line.c_str());
    }
    set(offered_, update::offered(), "update_offered");
    set(automatic_, opt_update_check() != 0, "update_automatic");
    set(opener_, found_ ? "Version " + status.newest + " is out" : Rml::String{"Updates"}, "update_opener");
    set(status_, line, "update_status");
    set(notes_, found_ ? shortened(status.notes) : Rml::String{}, "update_notes");
    set(label_, action_label(status), "update_label");
    set(action_, action_text(status), "update_action");
}

} // namespace lf2::ui
