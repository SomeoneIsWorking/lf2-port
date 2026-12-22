#ifndef LF2_UI_MENU_NAVIGATION_H
#define LF2_UI_MENU_NAVIGATION_H

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>

#include <string>
#include <string_view>
#include <vector>

/* Which page of the port menu is open and which of its rows has the focus.
 *
 * A page's rows carry a `nav` attribute in the markup. Up and Down walk the rows and wrap, as the
 * game's own menus do; Left and Right walk the cells of a row that has several. Showing or hiding
 * a page takes effect at the context's next update, so a focus change waits for settle(). */
namespace lf2::ui {

struct MenuPage {
    const char *id;
    const char *parent; /* the page Back returns to; empty on the first page */
    const char *title;
    const char *fighter; /* whose face the page shows: sprite/sys/<fighter>_f.bmp */
};

const MenuPage &menu_page(std::string_view id) noexcept;

class MenuNavigation {
  public:
    MenuNavigation() noexcept = default;

    [[nodiscard]] const MenuPage &page() const
    {
        return *page_;
    }

    void open();
    void show(const std::string &id);
    /* Returns to the parent page, on the row that opened this one. False on the first page. */
    bool back();
    /* The next or previous page of Settings; nothing elsewhere. */
    void step_page(int direction);

    void move_row(Rml::ElementDocument &document, int direction);
    /* False when the focused row has no cells to walk. */
    bool move_cell(Rml::ElementDocument &document, int direction);
    /* The row under the pointer takes the focus. */
    void focus_hovered(Rml::Context &context);

    /* After the context's update: gives the open page its focus, and finds the nearest row when
     * the focused one has gone. True when the focus moved. */
    bool settle(Rml::ElementDocument &document);

  private:
    const MenuPage *page_ = &menu_page("menu");
    std::string wanted_; /* the id to focus; empty for the page's first row */
    bool pending_ = false;
    std::size_t row_ = 0; /* where the focus last was */
};

/* The element that has the menu's focus, or null. */
Rml::Element *menu_focused(Rml::ElementDocument &document);

} // namespace lf2::ui

#endif
