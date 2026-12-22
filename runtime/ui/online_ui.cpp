#include "online_ui.h"

#include "menu_document.h"
#include "online_session.h"
#include "options.h"
#include "script.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <optional>
#include <string_view>

namespace lf2::ui {
namespace {

using netplay::OnlineView;
using Stage = OnlineView::Stage;

// While the page is open, the open games are fetched again this often.
constexpr std::chrono::seconds kRefreshEvery{10};

std::string clipboard_text()
{
    char *text = SDL_GetClipboardText();
    std::string out = text ? text : "";
    SDL_free(text);
    out.erase(std::remove_if(out.begin(), out.end(), [](char c) { return c == ' ' || c == '\n' || c == '\r'; }),
              out.end());
    return out;
}

Rml::String status_text(const OnlineView &view, bool copied)
{
    switch (view.stage) {
    case Stage::Idle: return "Host a game, or paste a friend's code";
    case Stage::Asking: return "Asking the host for a seat...";
    case Stage::Starting: return "Making a code...";
    case Stage::Inviting: return copied ? "Code copied: send it to a friend" : "Copy your code and send it to a friend";
    case Stage::Joining: return "Reaching the host...";
    case Stage::Replying:
        return view.host ? "Paste the reply your friend sends back" : "Copy your reply code and send it to the host";
    case Stage::Syncing: return "Joining the game...";
    case Stage::Playing: return view.host ? "Playing online as player 1" : "Playing online as player 2";
    case Stage::Failed: return view.problem;
    }
    return {};
}

std::string join_row_id(int row)
{
    return "online-join-" + std::to_string(row);
}

// The JOIN row the player's focus is on, if it is one.
std::optional<int> focused_join_row(Rml::ElementDocument &document)
{
    const Rml::Element *focused = document.GetContext() ? document.GetContext()->GetFocusElement() : nullptr;
    if (!focused) {
        return std::nullopt;
    }
    for (int row = 0; row < OnlinePage::kLobbyRows; ++row) {
        if (focused->GetId() == join_row_id(row)) {
            return row;
        }
    }
    return std::nullopt;
}

void focus(Rml::ElementDocument &document, const std::string &id)
{
    if (Rml::Element *element = document.GetElementById(id)) {
        element->Focus(true);
    }
}

} // namespace

std::string OnlinePage::markup()
{
    const std::string status = "<div class=\"status\">{{online_status}}</div>";
    std::string online = status;
    online += menu_action("Host a game", "online-host", "{{online_host_label}}", "online_host",
                          "Start a game for a friend to join. You play as player 1.");
    online +=
        menu_action("Your code", "online-copy", "{{online_copy_label}}", "online_copy",
                    "Send it to one friend. It works once, for ten minutes. You learn each other's internet address.");
    online += menu_action("Join by code", "online-paste", "{{online_paste_label}}", "online_paste",
                          "Copy the code your friend sent, then choose this. You learn each other's internet address.");
    online += menu_action("List my game", "online-list", "{{online_listed ? 'On' : 'Off'}}", "online_toggle_listed",
                          "Show a game you host under Open games. Anyone who asks to join it learns your address.");
    online += menu_action("Open games", "open-lobbies", "{{online_lobbies_label}}", "show_page('lobbies')",
                          "Games other players have listed.");
    online += menu_choice("Leave online game", "online-leave", "online_leave", "online_active");

    std::string lobbies = status;
    for (int i = 0; i < kLobbyRows; ++i) {
        const std::string n = std::to_string(i);
        lobbies += menu_action("{{online_lobby" + n + "}}", join_row_id(i), "Join", "online_join('" + n + "')",
                               "Ask this player for a seat in their game.", "online_lobby_count > " + n);
    }
    lobbies += menu_action("{{online_lobbies_label}}", "online-refresh", "Refresh", "online_refresh",
                           "Look for listed games again. The list also refreshes by itself.");
    return menu_pane("online", online) + menu_pane("lobbies", lobbies);
}

void OnlinePage::bind(Rml::DataModelConstructor &model)
{
    model.Bind("online_status", &status_);
    model.Bind("online_host_label", &host_label_);
    model.Bind("online_copy_label", &copy_label_);
    model.Bind("online_paste_label", &paste_label_);
    model.Bind("online_lobbies_label", &lobbies_label_);
    model.Bind("online_listed", &listed_);
    model.Bind("online_active", &active_);
    model.Bind("online_lobby_count", &lobby_count_);
    for (int i = 0; i < kLobbyRows; ++i) {
        model.Bind("online_lobby" + std::to_string(i), &lobby_names_[i]);
    }
    model.BindEventCallback("online_host", [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) {
        copied_.clear();
        pasted_problem_.clear();
        netplay::online_host();
    });
    model.BindEventCallback("online_copy",
                            [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { copy_code(); });
    model.BindEventCallback("online_paste",
                            [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { paste_code(); });
    model.BindEventCallback(
        "online_toggle_listed",
        [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) { netplay::online_set_listed(!listed_); });
    model.BindEventCallback("online_leave", [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) {
        copied_.clear();
        pasted_problem_.clear();
        netplay::online_leave();
    });
    model.BindEventCallback("online_refresh", [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &) {
        refreshed_ = std::chrono::steady_clock::now();
        netplay::online_refresh_lobbies();
    });
    model.BindEventCallback("online_join", [this](Rml::DataModelHandle, Rml::Event &, const Rml::VariantList &args) {
        if (!args.empty()) {
            join(args[0].Get<int>());
        }
    });
}

void OnlinePage::copy_code()
{
    const OnlineView view = netplay::online_view();
    if (view.code.empty()) {
        return;
    }
    if (SDL_SetClipboardText(view.code.c_str())) {
        copied_ = view.code;
    } else {
        pasted_problem_ = "The clipboard refused the code";
    }
}

void OnlinePage::paste_code()
{
    pasted_problem_ = netplay::online_paste(clipboard_text());
}

void OnlinePage::join(int row)
{
    // Input runs before update(), so lobbies_ is the list the pressed row was drawn from.
    if (row < 0 || row >= static_cast<int>(lobbies_.size())) {
        return;
    }
    copied_.clear();
    pasted_problem_.clear();
    netplay::online_join(lobbies_[static_cast<std::size_t>(row)]);
}

void OnlinePage::follow_focus(Rml::ElementDocument &document, int row, const std::string &id)
{
    const int count = std::min(static_cast<int>(lobbies_.size()), kLobbyRows);
    const auto kept =
        std::find_if(lobbies_.begin(), lobbies_.end(), [&](const lucent::p2p::Lobby &lobby) { return lobby.id == id; });
    const int now = kept != lobbies_.end() ? static_cast<int>(kept - lobbies_.begin()) : std::min(row, count - 1);
    if (now >= kLobbyRows) {
        return;
    }
    if (now < 0) {
        focus(document, "online-refresh");
    } else if (now != row) {
        focus(document, join_row_id(now));
    }
}

void OnlinePage::update(Rml::DataModelHandle model, Rml::ElementDocument &document, const Rml::String &page)
{
    const OnlineView view = netplay::online_view();
    const bool copied = !view.code.empty() && view.code == copied_;
    Rml::String status = pasted_problem_.empty() ? status_text(view, copied) : Rml::String{pasted_problem_};
    const bool meeting = view.stage == Stage::Starting || view.stage == Stage::Inviting ||
                         view.stage == Stage::Joining || view.stage == Stage::Replying;
    const Rml::String host_label = view.host && meeting ? "Hosting" : "Host";
    const Rml::String copy_label = view.code.empty() ? "-" : copied ? "Copied" : "Copy";
    const Rml::String paste_label = view.host && meeting ? "Paste reply" : "Paste";
    const bool active = view.stage != Stage::Idle && view.stage != Stage::Failed;
    const bool listed = opt_online_listed() != 0;

    const auto now = std::chrono::steady_clock::now();
    const bool open = page == "online" || page == "lobbies";
    if (open && now - refreshed_ >= kRefreshEvery) {
        refreshed_ = now;
        netplay::online_refresh_lobbies();
    }
    const std::optional<int> focused = page == "lobbies" ? focused_join_row(document) : std::nullopt;
    std::string focused_id;
    if (focused && *focused < static_cast<int>(lobbies_.size())) {
        focused_id = lobbies_[static_cast<std::size_t>(*focused)].id;
    }
    lobbies_ = netplay::online_lobbies();
    if (focused && !focused_id.empty()) {
        follow_focus(document, *focused, focused_id);
    }
    const int count = std::min(static_cast<int>(lobbies_.size()), kLobbyRows);
    for (int i = 0; i < count; ++i) {
        const lucent::p2p::Lobby &lobby = lobbies_[static_cast<std::size_t>(i)];
        // Its host's own key, never the title a stranger wrote.
        const Rml::String name = "Little Fighter 2 (" + lobby.host.substr(0, 8) + ")";
        if (lobby_names_[i] != name) {
            lobby_names_[i] = name;
            model.DirtyVariable("online_lobby" + std::to_string(i));
        }
    }
    if (page == "lobbies") {
        script_observe_lobbies(count);
    }
    const Rml::String lobbies_label = count == 0 ? "None yet" : std::to_string(count) + " open";

    const auto set = [&model](auto &field, const auto &value, const char *name) {
        if (field != value) {
            field = value;
            model.DirtyVariable(name);
        }
    };
    set(status_, status, "online_status");
    set(host_label_, host_label, "online_host_label");
    set(copy_label_, copy_label, "online_copy_label");
    set(paste_label_, paste_label, "online_paste_label");
    set(lobbies_label_, lobbies_label, "online_lobbies_label");
    set(active_, active, "online_active");
    set(lobby_count_, count, "online_lobby_count");
    set(listed_, listed, "online_listed");
}

} // namespace lf2::ui
