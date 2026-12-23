#ifndef LF2_UI_UPDATE_UI_H
#define LF2_UI_UPDATE_UI_H

#include <RmlUi/Core.h>
#include <self_update/self_update.h>

#include <string>

namespace lf2::ui {

// The port menu's Updates page: what is new, one row that checks, updates or restarts, and whether
// the port looks by itself. The update itself is runtime/app/update.cpp's.
class UpdatePage {
  public:
    UpdatePage() noexcept = default;

    // The first page's row, which names a newer version once there is one. Not over a match.
    [[nodiscard]] static std::string opener();
    [[nodiscard]] static std::string markup();
    void bind(Rml::DataModelConstructor &model);
    // Every frame the menu is up, after its input, with the page the menu shows.
    void update(Rml::DataModelHandle model, const Rml::String &page);

  private:
    void act();

    bool offered_ = false;
    bool automatic_ = false;
    bool asked_ = false; // the player chose to update and is still on the page
    self_update::Step step_ = self_update::Step::Idle;
    bool found_ = false;
    bool installable_ = false;
    Rml::String opener_;
    Rml::String status_;
    Rml::String notes_;
    Rml::String label_;
    Rml::String action_;
};

} // namespace lf2::ui

#endif
