// The card layout of a small window: a padded column ending in a row of
// buttons (toolkit-parts R36).
#ifndef SOLIBRE_TOOLKIT_CARD_LAYOUT_H_
#define SOLIBRE_TOOLKIT_CARD_LAYOUT_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// Makes `window`'s content a column padded `card.padding`, with gap
/// `card.gap` and fill `card.fill`, its children stretched, and gives the
/// column, or the error the window refuses it with. The dialogs and the About
/// window are made so.
[[nodiscard]] SOLIBRE_TOOLKIT_EXPORT
    std::expected<std::reference_wrapper<Column>, Error>
    SetCardContent(Window &window);

/// Adds to `card` a row aligned `end` with gap `card.gap`, where the card's
/// buttons go, and gives it, or the rule that was broken.
[[nodiscard]] SOLIBRE_TOOLKIT_EXPORT
    std::expected<std::reference_wrapper<Row>, Error>
    AddButtonRow(Column &card);

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_CARD_LAYOUT_H_
