// The parts Text Editor's windows build alike: the card column of an alert or
// a dialog, a row of buttons, and the closed notice a window posts.
#ifndef SOLIBRE_TEXT_EDITOR_WINDOW_PARTS_H_
#define SOLIBRE_TEXT_EDITOR_WINDOW_PARTS_H_

#include <memory>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "ignore.h"

namespace solibre::texteditor {

/// Makes `window`'s content a column with a card's padding and gap, its
/// children stretched, and gives the column, or null when the window refuses.
[[nodiscard]] inline toolkit::Column *SetCardContent(toolkit::Window &window) {
  const auto content = window.SetContent(std::make_unique<toolkit::Column>());
  if (!content) {
    return nullptr;
  }
  toolkit::Column &column = content->get();
  Ignore(column.SetPadding(toolkit::Metric::Role("card.padding")));
  Ignore(column.SetGap(toolkit::Metric::Role("card.gap")));
  Ignore(column.SetAlign(toolkit::Align::kStretch));
  return &column;
}

/// Adds a row to `column` for buttons, aligned to the end, and gives it, or
/// null when the column refuses.
[[nodiscard]] inline toolkit::Row *AddButtonRow(toolkit::Container &column) {
  auto added = column.Add(std::make_unique<toolkit::Row>());
  if (!added) {
    return nullptr;
  }
  toolkit::Row &row = added->get();
  Ignore(row.SetJustify(toolkit::Justify::kEnd));
  Ignore(row.SetGap(toolkit::Metric::Role("card.gap")));
  return &row;
}

/// Posts, to the end of the turn, `shared`'s `on_closed`, if its owner still
/// lives and has one.
template <typename Shared>
void PostClosed(toolkit::Application &application,
                const std::shared_ptr<Shared> &shared) {
  application.Post([shared] {
    if (shared->live && shared->handlers.on_closed) {
      shared->handlers.on_closed();
    }
  });
}

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_WINDOW_PARTS_H_
