// The parts the sidebar widgets share: a row's icon, its button and its
// content, in the look Files' sidebar had, and the icon button of the compact
// strip (toolkit-showcase R1, R15, R17).
#ifndef SOLIBRE_TOOLKIT_API_SIDEBAR_PARTS_H_
#define SOLIBRE_TOOLKIT_API_SIDEBAR_PARTS_H_

#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/types.h>

#include "core/sidebar_rows.h"

namespace solibre::toolkit::detail {

/// The fill of a row, and of the selected one.
inline constexpr const char *kRowFill = "sidebar.item";
inline constexpr const char *kRowFillSelected = "sidebar.item.fill.selected";

/// The space at each side of a row's content.
inline constexpr int kRowPadding = 8;

/// Whether `title` is a row's title: 1 to 255 bytes of display text.
[[nodiscard]] bool RowTitleOk(const std::string &title);

/// Whether `icon`, if any, is one a row can have: a bundle icon has a name.
[[nodiscard]] bool RowIconOk(const std::optional<RowIcon> &icon);

/// The icon of a row, 16 units across; an empty image, which keeps the icon's
/// place, when its file cannot be read (`kIconUnreadable`).
[[nodiscard]] std::unique_ptr<Image> MakeRowIcon(Application &application,
                                                 const RowIcon &icon);

/// A button that is a row: 28 units high, padded `padding` at its sides.
[[nodiscard]] std::unique_ptr<Button> MakeRowButton(int padding);

/// An icon button of the compact strip, `width` units wide and 32 high, with
/// `icon` centered and no label, which the caller gives.
[[nodiscard]] std::unique_ptr<Button> MakeIconButton(Application &application,
                                                     const RowIcon &icon,
                                                     int width);

/// What a row button shows: its icon, when it has one that can be read, and
/// its title on one line.
[[nodiscard]] std::unique_ptr<Row> MakeRowContent(
    Application &application, const std::string &title,
    const std::optional<RowIcon> &icon);

/// The ring key that a key press is: Up, Down, Home, End, Left or Right (X11
/// keysyms); none for a release or any other key.
[[nodiscard]] std::optional<SidebarKey> SidebarKeyOf(const Key &key);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_SIDEBAR_PARTS_H_
