// What a window's browser keeps beside its folder: its sort, hidden setting
// and filter, its own refresh, type-ahead and paging, the path bar's crumbs,
// the counts of folders and the pinned folders (files-app R14, R16, R17, R20 to
// R22, R24, R27, R30). The folder, history and selection are in browser.cc.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "browser.h"
#include "files_ports.h"
#include "listing.h"
#include "places.h"

namespace solibre::files {

namespace {

// The search starts empty again after this many milliseconds without a press
// (R16).
constexpr std::uint64_t kSearchMilliseconds = 1000;

// The most crumbs shown whole: with more, the first, `…` and the last three
// are (R14).
constexpr std::size_t kMostCrumbs = 4;
constexpr std::size_t kLastCrumbs = 3;

// `path` with the folder `from` it is at or below moved to `to`.
std::string Moved(const std::string &path, const std::string &from,
                  const std::string &to) {
  return to + path.substr(from.size());
}

}  // namespace

void Browser::SortBy(Column column) {
  const auto keep = SelectedName();
  options_.descending = options_.column == column && !options_.descending;
  options_.column = column;
  Rearrange(keep);
}

void Browser::SetHidden(bool hidden) {
  const auto keep = SelectedName();
  options_.hidden = hidden;
  // What a folder's row counts depends on it.
  counts_.clear();
  Rearrange(keep);
}

void Browser::SetFilter(std::string filter) {
  const auto keep = SelectedName();
  options_.filter = std::move(filter);
  Rearrange(keep);
}

bool Browser::First() { return Selectable() != 0 && Select(0); }

bool Browser::Last() {
  const std::size_t rows = Selectable();
  return rows != 0 && Select(rows - 1);
}

bool Browser::PageUp(std::size_t rows) {
  const std::size_t count = Selectable();
  if (count == 0) {
    return false;
  }
  if (!selected_) {
    return Select(count - 1);
  }
  const std::size_t page = std::max<std::size_t>(rows, 1);
  return Select(*selected_ > page ? *selected_ - page : 0);
}

bool Browser::PageDown(std::size_t rows) {
  const std::size_t count = Selectable();
  if (count == 0) {
    return false;
  }
  if (!selected_) {
    return Select(0);
  }
  const std::size_t page = std::max<std::size_t>(rows, 1);
  return Select(std::min(*selected_ + page, count - 1));
}

bool Browser::TypeAhead(const std::string &text) {
  const std::uint64_t now = clock_->Steady();
  if (now - searched_at_ >= kSearchMilliseconds) {
    search_.clear();
  }
  searched_at_ = now;
  search_ += Lowered(text);
  for (std::size_t row = 0; row < shown_->Count(); ++row) {
    if (Lowered(shown_->RowAt(row).shown).starts_with(search_)) {
      selected_ = row;
      return true;
    }
  }
  return false;
}

void Browser::Reload(const std::optional<std::string> &select) {
  Load(select ? select : SelectedName());
}

void Browser::Follow(const std::string &from, const std::string &to) {
  for (std::string &path : history_) {
    if (AtOrBelow(path, from)) {
      path = Moved(path, from, to);
    }
  }
}

void Browser::Leave(const std::string &folder, const std::string &to) {
  const bool shown_left = AtOrBelow(Path(), folder);
  for (std::string &path : history_) {
    if (AtOrBelow(path, folder)) {
      path = to;
    }
  }
  if (shown_left) {
    Change();
  }
}

std::vector<Crumb> Browser::Crumbs() const {
  const bool trash = ShowsTrash();
  const std::string root = trash ? TrashItems(places_) : places_.home;
  std::vector<Crumb> crumbs{
      {.label = trash ? "Trash" : "Home", .folder = root}};
  std::string folder = root;
  const std::string below = Path().size() > root.size()
                                ? Path().substr(root.size() + 1)
                                : std::string();
  std::size_t start = 0;
  while (start < below.size()) {
    const std::size_t end = std::min(below.find('/', start), below.size());
    folder += '/' + below.substr(start, end - start);
    crumbs.push_back({.label = DisplayName(below.substr(start, end - start)),
                      .folder = folder});
    start = end + 1;
  }
  if (crumbs.size() > kMostCrumbs) {
    crumbs.erase(crumbs.begin() + 1, crumbs.end() - kLastCrumbs);
    crumbs.insert(crumbs.begin() + 1,
                  {.label = std::string(kEllipsis), .folder = {}});
  }
  return crumbs;
}

std::string Browser::CountText(std::size_t row) {
  if (row >= shown_->Count()) {
    return {};
  }
  const Row &entry = shown_->RowAt(row);
  if (entry.kind != Kind::kFolder) {
    return {};
  }
  const auto found = counts_.find(entry.name);
  if (found != counts_.end()) {
    return found->second;
  }
  const auto counted =
      source_->Count((std::filesystem::path(Path()) / entry.name).string(),
                     options_.hidden, kMostEntries);
  std::string text = files::CountText(counted);
  counts_.emplace(entry.name, text);
  return text;
}

void Browser::SetPins(std::vector<std::string> pins) {
  pins_ = std::move(pins);
}

std::vector<SidebarButton> Browser::Sidebar(bool with_trash) const {
  return SidebarButtons(places_, pins_, with_trash);
}

void Browser::Rearrange(const std::optional<std::string> &keep) {
  shown_ = std::make_shared<const Arrangement>(Arrange(listing_, options_));
  selected_.reset();
  if (keep) {
    for (std::size_t row = 0; row < shown_->Count(); ++row) {
      if (shown_->RowAt(row).name == *keep) {
        selected_ = row;
        break;
      }
    }
  }
  message_ = unreadable_;
  if (unreadable_.empty() && shown_->Size() == 0) {
    if (!options_.filter.empty()) {
      message_ = "No items match";
    } else {
      message_ = ShowsTrash() ? "The Trash is empty" : "This folder is empty";
    }
  }
}

std::optional<std::string> Browser::SelectedName() const {
  if (!selected_) {
    return std::nullopt;
  }
  return shown_->RowAt(*selected_).name;
}

}  // namespace solibre::files
