#include "menu_navigation.h"

#include <RmlUi/Core/Element.h>

#include <algorithm>
#include <array>
#include <cstring>

namespace lf2::ui {
namespace {

constexpr std::array<MenuPage, 10> PAGES = {{
    {"menu", "", "Menu", "freeze"},
    {"settings", "menu", "Settings", "dennis"},
    {"display", "settings", "Display", "henry"},
    {"lighting", "settings", "Lighting", "firen"},
    {"sprites", "settings", "Sprites", "woody"},
    {"controls", "settings", "Controls", "davis"},
    {"cheats", "menu", "Cheats", "louis"},
    {"online", "menu", "Play online", "john"},
    {"lobbies", "online", "Open games", "deep"},
    {"updates", "menu", "Updates", "rudolf"},
}};

using Row = std::vector<Rml::Element *>;

Rml::Element *row_of(Rml::Element *element)
{
    while (element && element->GetTagName() != "row") {
        element = element->GetParentNode();
    }
    return element;
}

/* The focusable elements on the open page, one entry per row, in document order. */
std::vector<Row> visible_rows(Rml::ElementDocument &document)
{
    Rml::ElementList found;
    document.QuerySelectorAll(found, "[nav]");
    std::vector<Row> rows;
    const Rml::Element *last = nullptr;
    for (Rml::Element *element : found) {
        if (!element->IsVisible(true)) {
            continue;
        }
        const Rml::Element *row = row_of(element);
        if (rows.empty() || row != last) {
            rows.emplace_back();
        }
        rows.back().push_back(element);
        last = row;
    }
    return rows;
}

struct Place {
    std::size_t row;
    std::size_t cell;
    bool found;
};

Place place_of(const std::vector<Row> &rows, const Rml::Element *element)
{
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const auto at = std::find(rows[r].begin(), rows[r].end(), element);
        if (at != rows[r].end()) {
            return {r, static_cast<std::size_t>(at - rows[r].begin()), true};
        }
    }
    return {0, 0, false};
}

std::size_t wrapped(std::size_t at, int direction, std::size_t count)
{
    return (at + count + static_cast<std::size_t>(direction < 0 ? count - 1 : 1)) % count;
}

void focus(Rml::Element *element)
{
    element->Focus(true);
    element->ScrollIntoView(Rml::ScrollAlignment::Nearest);
}

} // namespace

const MenuPage &menu_page(std::string_view id) noexcept
{
    const auto at = std::find_if(PAGES.begin(), PAGES.end(), [&](const MenuPage &page) { return id == page.id; });
    return at == PAGES.end() ? PAGES.front() : *at;
}

Rml::Element *menu_focused(Rml::ElementDocument &document)
{
    Rml::Element *focused = document.GetContext() ? document.GetContext()->GetFocusElement() : nullptr;
    return focused && focused->HasAttribute("nav") ? focused : nullptr;
}

void MenuNavigation::open()
{
    show("menu");
}

void MenuNavigation::show(const std::string &id)
{
    page_ = &menu_page(id);
    wanted_.clear();
    pending_ = true;
}

bool MenuNavigation::back()
{
    if (page_->parent[0] == '\0') {
        return false;
    }
    const std::string opener = std::string{"open-"} + page_->id;
    show(page_->parent);
    wanted_ = opener;
    return true;
}

void MenuNavigation::step_page(int direction)
{
    if (std::strcmp(page_->parent, "settings") != 0) {
        return;
    }
    std::vector<const MenuPage *> siblings;
    for (const MenuPage &page : PAGES) {
        if (std::strcmp(page.parent, "settings") == 0) {
            siblings.push_back(&page);
        }
    }
    const auto at = static_cast<std::size_t>(std::find(siblings.begin(), siblings.end(), page_) - siblings.begin());
    show(siblings[wrapped(at, direction, siblings.size())]->id);
}

void MenuNavigation::move_row(Rml::ElementDocument &document, int direction)
{
    const std::vector<Row> rows = visible_rows(document);
    if (rows.empty()) {
        return;
    }
    const Place from = place_of(rows, menu_focused(document));
    const Row &to = rows[from.found ? wrapped(from.row, direction, rows.size()) : 0];
    focus(to[std::min(from.cell, to.size() - 1)]);
}

bool MenuNavigation::move_cell(Rml::ElementDocument &document, int direction)
{
    const std::vector<Row> rows = visible_rows(document);
    const Place from = place_of(rows, menu_focused(document));
    if (!from.found || rows[from.row].size() < 2) {
        return false;
    }
    focus(rows[from.row][wrapped(from.cell, direction, rows[from.row].size())]);
    return true;
}

void MenuNavigation::focus_hovered(Rml::Context &context)
{
    Rml::Element *element = context.GetHoverElement();
    while (element && !element->HasAttribute("nav")) {
        element = element->GetParentNode();
    }
    if (element && element != context.GetFocusElement()) {
        element->Focus(true);
    }
}

bool MenuNavigation::settle(Rml::ElementDocument &document)
{
    const std::vector<Row> rows = visible_rows(document);
    if (rows.empty()) {
        return false;
    }
    const Place at = place_of(rows, menu_focused(document));
    if (!pending_ && at.found) {
        row_ = at.row;
        return false;
    }
    Rml::Element *target = pending_ ? rows.front().front() : rows[std::min(row_, rows.size() - 1)].front();
    if (pending_ && !wanted_.empty()) {
        Rml::Element *wanted = document.GetElementById(wanted_);
        if (place_of(rows, wanted).found) {
            target = wanted;
        }
    }
    pending_ = false;
    focus(target);
    row_ = place_of(rows, target).row;
    return true;
}

} // namespace lf2::ui
