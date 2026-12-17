#include <solibre/toolkit/card_layout.h>

#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

namespace solibre::toolkit {

std::expected<std::reference_wrapper<Column>, Error> SetCardContent(
    Window &window) {
  const auto content = window.SetContent(std::make_unique<Column>());
  if (!content) {
    return std::unexpected(content.error());
  }
  Column &column = content->get();
  // The roles are the theme's own, so the calls cannot be refused.
  Ignore(column.SetPadding(Metric::Role("card.padding")));
  Ignore(column.SetGap(Metric::Role("card.gap")));
  Ignore(column.SetFill("card.fill"));
  Ignore(column.SetAlign(Align::kStretch));
  return std::ref(column);
}

std::expected<std::reference_wrapper<Row>, Error> AddButtonRow(Column &card) {
  const auto added = card.Add(std::make_unique<Row>());
  if (!added) {
    return std::unexpected(added.error());
  }
  Row &row = added->get();
  Ignore(row.SetJustify(Justify::kEnd));
  Ignore(row.SetGap(Metric::Role("card.gap")));
  return std::ref(row);
}

}  // namespace solibre::toolkit
