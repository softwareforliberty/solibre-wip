#include <solibre/toolkit/list.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <iterator>
#include <memory>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/rows.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

List::List()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kList,
                                                  detail::ListLook())) {
  Node().OnRowsWanted([this](const detail::RowsChange &change) {
    for (const std::uint32_t row : change.drop) {
      Drop(row);
    }
    for (const std::uint32_t row : change.build) {
      Build(row);
    }
  });
}

List::~List() { LeaveParent(); }

std::expected<void, Error> List::SetRowCount(int rows) {
  auto set = detail::edit::SetRowCount(Node().State(), rows);
  if (set || set.error() != Error::kRowsBelowChild) {
    return set;
  }
  // The rows the list holds at or past the new count go first, in the same
  // turn, so the count never breaks the tree rule. Their removals and the
  // count must fit in the turn's transaction, or nothing is dropped.
  const auto first = static_cast<std::uint32_t>(rows);
  const auto dropped = static_cast<std::size_t>(
      std::distance(rows_.lower_bound(first), rows_.end()));
  if (const auto room = detail::edit::CheckRoom(Node().State(), dropped + 1);
      !room) {
    return room;
  }
  rows_.erase(rows_.lower_bound(first), rows_.end());
  return detail::edit::SetRowCount(Node().State(), rows);
}

std::expected<void, Error> List::SetRowHeight(int height) {
  return detail::edit::SetRowHeight(Node().State(), height);
}

void List::SetRowBuilder(
    std::function<std::unique_ptr<Widget>(std::uint32_t)> builder) {
  builder_ = std::move(builder);
}

// The row's box, which is destroyed with the widget it holds, takes its node
// out of the list.
void List::Drop(std::uint32_t row) { rows_.erase(row); }

void List::Build(std::uint32_t row) {
  if (!builder_) {
    return;
  }
  std::unique_ptr<Widget> content = builder_(row);
  if (!content) {
    return;
  }
  auto box = std::make_unique<Box>();
  if (!detail::edit::Restyle(box->Node().State(), detail::ListRowLook()) ||
      !box->Add(std::move(content)) ||
      !Node().State().Adopt(box->Node().State(),
                            detail::Placement{nullptr, row})) {
    return;
  }
  rows_[row] = std::move(box);
}

}  // namespace solibre::toolkit
