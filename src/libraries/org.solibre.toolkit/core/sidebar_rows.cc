#include "core/sidebar_rows.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace solibre::toolkit::detail {

namespace {

// An ASCII letter in lower case; any other byte as it is.
char Lower(char letter) {
  return (letter >= 'A' && letter <= 'Z')
             ? static_cast<char>(letter + 'a' - 'A')
             : letter;
}

// Whether `haystack` holds `needle`, ASCII letters compared without case.
bool Contains(std::string_view haystack, std::string_view needle) {
  return needle.empty() ||
         !std::ranges::search(haystack, needle, [](char left, char right) {
            return Lower(left) == Lower(right);
          }).empty();
}

}  // namespace

void SidebarRows::Set(std::vector<SidebarRowSpec> rows) {
  std::vector<bool> expanded(rows.size(), false);
  for (std::size_t each = 0; each < std::min(rows.size(), rows_.size());
       ++each) {
    const SidebarRowSpec &now = rows.at(each);
    const SidebarRowSpec &before = rows_.at(each);
    expanded.at(each) = expanded_.at(each) && now.kind == before.kind &&
                        now.title == before.title;
  }
  rows_ = std::move(rows);
  expanded_ = std::move(expanded);
  selected_.reset();
  focused_.reset();
}

bool SidebarRows::Matches(const SidebarRowSpec &row, std::string_view text) {
  return Contains(row.title, text) ||
         std::ranges::any_of(row.keywords, [&](const std::string &word) {
           return Contains(word, text);
         });
}

std::optional<std::size_t> SidebarRows::ParentOf(std::size_t row) const {
  if (row >= rows_.size() || rows_.at(row).kind != SidebarRowKind::kChild) {
    return std::nullopt;
  }
  for (std::size_t above = row; above-- > 0;) {
    if (rows_.at(above).kind != SidebarRowKind::kChild) {
      return above;
    }
  }
  return std::nullopt;
}

bool SidebarRows::HasChildren(std::size_t row) const {
  return row + 1 < rows_.size() &&
         rows_.at(row).kind == SidebarRowKind::kPage &&
         rows_.at(row + 1).kind == SidebarRowKind::kChild;
}

bool SidebarRows::ExpandedByUser(std::size_t row) const {
  return row < expanded_.size() && expanded_.at(row);
}

bool SidebarRows::Expanded(std::size_t row) const {
  if (!HasChildren(row)) {
    return false;
  }
  if (search_.empty()) {
    return ExpandedByUser(row);
  }
  for (std::size_t child = row + 1;
       child < rows_.size() && rows_.at(child).kind == SidebarRowKind::kChild;
       ++child) {
    if (Matches(rows_.at(child), search_)) {
      return true;
    }
  }
  return false;
}

void SidebarRows::SetExpanded(std::size_t row, bool expanded) {
  if (!HasChildren(row)) {
    return;
  }
  expanded_.at(row) = expanded;
  // The ring of a child that the collapse hides goes to its parent (R5).
  if (!expanded && focused_ && ParentOf(*focused_) == row) {
    focused_ = row;
  }
}

void SidebarRows::Toggle(std::size_t row) {
  if (search_.empty()) {
    SetExpanded(row, !ExpandedByUser(row));
  }
}

void SidebarRows::SetSearch(std::string text) { search_ = std::move(text); }

bool SidebarRows::RowShown(std::size_t row) const {
  const SidebarRowSpec &spec = rows_.at(row);
  if (spec.kind == SidebarRowKind::kChild) {
    if (!search_.empty()) {
      return Matches(spec, search_);
    }
    return ExpandedByUser(ParentOf(row).value_or(row));
  }
  return search_.empty() || Matches(spec, search_) || Expanded(row);
}

bool SidebarRows::Shown(std::size_t row) const {
  if (row >= rows_.size()) {
    return false;
  }
  if (rows_.at(row).kind != SidebarRowKind::kHeader) {
    return RowShown(row);
  }
  // A header shows with a row under it.
  for (std::size_t under = row + 1;
       under < rows_.size() && rows_.at(under).kind != SidebarRowKind::kHeader;
       ++under) {
    if (RowShown(under)) {
      return true;
    }
  }
  return search_.empty();
}

bool SidebarRows::AnyShown() const {
  for (std::size_t row = 0; row < rows_.size(); ++row) {
    if (Shown(row)) {
      return true;
    }
  }
  return false;
}

bool SidebarRows::Selectable(std::size_t row) const {
  return row < rows_.size() && rows_.at(row).kind != SidebarRowKind::kHeader;
}

std::optional<std::size_t> SidebarRows::FirstShownSelectable() const {
  for (std::size_t row = 0; row < rows_.size(); ++row) {
    if (Selectable(row) && Shown(row)) {
      return row;
    }
  }
  return std::nullopt;
}

std::optional<std::size_t> SidebarRows::FirstMatching() const {
  for (std::size_t row = 0; row < rows_.size(); ++row) {
    if (Selectable(row) && Shown(row) && Matches(rows_.at(row), search_)) {
      return row;
    }
  }
  return std::nullopt;
}

bool SidebarRows::Select(std::optional<std::size_t> row) {
  if (!row) {
    selected_.reset();
    return true;
  }
  if (!Selectable(*row)) {
    return false;
  }
  selected_ = row;
  focused_ = row;
  if (const auto parent = ParentOf(*row)) {
    SetExpanded(*parent, true);
  }
  return true;
}

std::optional<std::size_t> SidebarRows::Filled() const {
  if (!selected_) {
    return std::nullopt;
  }
  if (Shown(*selected_)) {
    return selected_;
  }
  // A collapse hides a child, so its parent is drawn filled (R5); a search
  // that hides a row fills nothing.
  const auto parent = ParentOf(*selected_);
  if (parent && search_.empty()) {
    return parent;
  }
  return std::nullopt;
}

std::optional<std::size_t> SidebarRows::Ring() const {
  if (focused_ && Shown(*focused_)) {
    return focused_;
  }
  if (const auto filled = Filled()) {
    return filled;
  }
  return FirstShownSelectable();
}

std::vector<std::size_t> SidebarRows::Stops() const {
  std::vector<std::size_t> stops;
  for (std::size_t row = 0; row < rows_.size(); ++row) {
    if (Selectable(row) && Shown(row)) {
      stops.push_back(row);
    }
  }
  return stops;
}

std::optional<std::size_t> SidebarRows::From() const {
  if (focused_ && Shown(*focused_)) {
    return focused_;
  }
  return Filled();
}

namespace {

// The stop after `from`, or before it; the first or the last with none, and
// none at the end of the stops.
std::optional<std::size_t> Neighbour(const std::vector<std::size_t> &stops,
                                     std::optional<std::size_t> from,
                                     bool after) {
  const auto at = from ? std::ranges::find(stops, *from) : stops.end();
  if (at == stops.end()) {
    return after ? stops.front() : stops.back();
  }
  if (after) {
    return at + 1 == stops.end() ? std::nullopt
                                 : std::optional<std::size_t>(*(at + 1));
  }
  return at == stops.begin() ? std::nullopt
                             : std::optional<std::size_t>(*(at - 1));
}

}  // namespace

std::optional<std::size_t> SidebarRows::Move(SidebarKey key) {
  const std::vector<std::size_t> stops = Stops();
  if (stops.empty()) {
    return std::nullopt;
  }
  const std::optional<std::size_t> from = From();
  std::optional<std::size_t> target;
  switch (key) {
    case SidebarKey::kHome:
      target = stops.front();
      break;
    case SidebarKey::kEnd:
      target = stops.back();
      break;
    case SidebarKey::kDown:
    case SidebarKey::kUp:
      target = Neighbour(stops, from, key == SidebarKey::kDown);
      break;
    case SidebarKey::kRight:
    case SidebarKey::kLeft:
      if (from) {
        target = Fold(*from, key == SidebarKey::kLeft);
      }
      break;
  }
  if (target) {
    focused_ = target;
  }
  return target;
}

std::optional<std::size_t> SidebarRows::Fold(std::size_t from, bool left) {
  const bool parent = HasChildren(from);
  if (parent && !search_.empty()) {
    // The search text decides what shows, so the arrow keys leave the
    // expansion the user left.
    return std::nullopt;
  }
  if (!left) {
    // Right expands a collapsed parent, and moves nothing.
    if (parent && !Expanded(from)) {
      SetExpanded(from, true);
    }
    return std::nullopt;
  }
  if (parent && Expanded(from)) {
    SetExpanded(from, false);
    return std::nullopt;
  }
  return ParentOf(from);
}

}  // namespace solibre::toolkit::detail
