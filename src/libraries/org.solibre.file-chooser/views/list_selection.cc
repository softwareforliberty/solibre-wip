#include <solibre/file-chooser/list_selection.h>

#include <cstddef>
#include <cstdint>
#include <optional>

#include <solibre/toolkit/list.h>

namespace solibre::filechooser {

namespace {

std::optional<std::size_t> RowOf(std::optional<std::uint32_t> row) {
  return row ? std::optional<std::size_t>(*row) : std::nullopt;
}

std::optional<std::uint32_t> ListRowOf(std::optional<std::size_t> row) {
  return row ? std::optional<std::uint32_t>(static_cast<std::uint32_t>(*row))
             : std::nullopt;
}

}  // namespace

std::optional<std::size_t> ListSelection::Selected() const {
  return list_ != nullptr ? RowOf(list_->Selected()) : held_;
}

void ListSelection::Select(std::optional<std::size_t> row) {
  if (list_ == nullptr) {
    held_ = row;
    return;
  }
  // A row the list doesn't have leaves the selection as it is.
  [[maybe_unused]] const auto set = list_->SetSelected(ListRowOf(row));
}

void ListSelection::Reset(std::optional<std::size_t> row) {
  list_ = nullptr;
  held_ = row;
}

void ListSelection::Attach(toolkit::List &list) {
  list_ = &list;
  // The row held was chosen among the rows this list was made for.
  [[maybe_unused]] const auto set = list.SetSelected(ListRowOf(held_));
  held_.reset();
}

void ListSelection::Detach() {
  if (list_ != nullptr) {
    held_ = RowOf(list_->Selected());
    list_ = nullptr;
  }
}

}  // namespace solibre::filechooser
