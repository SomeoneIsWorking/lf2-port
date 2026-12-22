#ifndef LF2_UI_ONLINE_UI_H
#define LF2_UI_ONLINE_UI_H

#include <RmlUi/Core.h>
#include <lucent/p2p/directory.h>

#include <chrono>
#include <string>
#include <vector>

namespace lf2::ui {

// The port menu's Play online page: host a game, copy this player's code, paste a friend's, list
// the game; and the Open games page under it, to join one. The session itself is runtime/netplay's.
class OnlinePage {
  public:
    static constexpr int kLobbyRows = 6;

    OnlinePage() noexcept = default;

    [[nodiscard]] static std::string markup();
    void bind(Rml::DataModelConstructor &model);
    // Every frame the menu is up, after its input, with the page the menu shows.
    void update(Rml::DataModelHandle model, Rml::ElementDocument &document, const Rml::String &page);

  private:
    void copy_code();
    void paste_code();
    void join(int row);
    // Keeps focus on the game a JOIN row showed, or on the row that took its place when it left.
    void follow_focus(Rml::ElementDocument &document, int row, const std::string &id);

    Rml::String status_;
    Rml::String host_label_;
    Rml::String copy_label_;
    Rml::String paste_label_;
    Rml::String lobbies_label_;
    bool listed_ = false;
    bool active_ = false;
    int lobby_count_ = 0;
    Rml::String lobby_names_[kLobbyRows];
    std::vector<lucent::p2p::Lobby> lobbies_;
    std::string copied_;
    std::string pasted_problem_;
    std::chrono::steady_clock::time_point refreshed_{};
};

} // namespace lf2::ui

#endif
