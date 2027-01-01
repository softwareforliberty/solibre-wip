// What a window's browser keeps beside its folder: its sort, hidden setting
// and filter, its own refresh, the path bar's crumbs (every folder, the bar
// eliding), the counts of folders and the pinned folders (files-app R14, R20 to
// R22, R24, R27, R30). The folder, history and selection are in browser.cc.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/listing.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end

namespace solibre::filechooser {

namespace {

// `path` with the folder `from` it is at or below moved to `to`.
std::string Moved(const std::string &path, const std::string &from,
                  const std::string &to) {
  return to + path.substr(from.size());
}

// The path bar's first button and what lies below it on the way to a path.
struct PathBarStart {
  Crumb first;
  std::string below;
};

// The first button is the Trash's `items/`, the home folder, or else `/`, the
// first character of every absolute path (R5).
PathBarStart FirstCrumb(const fileoperations::Places &places,
                        const std::string &path) {
  Crumb first{.label = std::string(kComputerName), .folder = path.substr(0, 1)};
  if (fileoperations::ShowsTrash(places, path)) {
    first = {.label = "Trash", .folder = fileoperations::TrashItems(places)};
  } else if (fileoperations::AtOrBelow(path, places.home)) {
    first = {.label = "Home", .folder = places.home};
  }
  std::string below =
      path.size() > first.folder.size() ? path.substr(first.folder.size()) : "";
  return {.first = std::move(first), .below = std::move(below)};
}

}  // namespace

void Browser::SortBy(Column column) {
  SetSort(column, options_.column == column && !options_.descending);
}

void Browser::SetSort(Column column, bool descending) {
  const auto keep = SelectedName();
  options_.column = column;
  options_.descending = descending;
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

void Browser::Reload(const std::optional<std::string> &select) {
  Load(select ? select : SelectedName());
}

void Browser::Follow(const std::string &from, const std::string &to) {
  for (std::string &path : history_) {
    if (fileoperations::AtOrBelow(path, from)) {
      path = Moved(path, from, to);
    }
  }
}

void Browser::Leave(const std::string &folder, const std::string &to) {
  const bool shown_left = fileoperations::AtOrBelow(Path(), folder);
  for (std::string &path : history_) {
    if (fileoperations::AtOrBelow(path, folder)) {
      path = to;
    }
  }
  if (shown_left) {
    Change();
  }
}

std::vector<Crumb> Browser::Crumbs() const {
  const PathBarStart start = FirstCrumb(places_, Path());
  std::vector<Crumb> crumbs{start.first};
  std::string folder = start.first.folder;
  std::size_t from = 0;
  // `below` may begin with a `/`, which is no segment.
  for (;;) {
    from = start.below.find_first_not_of('/', from);
    if (from == std::string::npos) {
      break;
    }
    const std::size_t end =
        std::min(start.below.find('/', from), start.below.size());
    const std::string segment = start.below.substr(from, end - from);
    folder = fileoperations::Join(folder, segment);
    crumbs.push_back(
        {.label = fileoperations::DisplayName(segment), .folder = folder});
    from = end;
  }
  return crumbs;
}

std::string Browser::CountText(std::size_t row) {
  if (row >= shown_->Count()) {
    return {};
  }
  const Row &entry = shown_->RowAt(row);
  if (entry.kind != fileoperations::Kind::kFolder) {
    return {};
  }
  const auto found = counts_.find(entry.name);
  if (found != counts_.end()) {
    return found->second;
  }
  const auto counted =
      source_->Count((std::filesystem::path(Path()) / entry.name).string(),
                     options_.hidden, fileoperations::kMostEntries);
  std::string text = fileoperations::CountText(counted);
  counts_.emplace(entry.name, text);
  return text;
}

void Browser::SetPins(std::vector<std::string> pins) {
  pins_ = std::move(pins);
}

std::vector<SidebarButton> Browser::Sidebar() const {
  return SidebarButtons(places_, pins_, reach_);
}

void Browser::Rearrange(const std::optional<std::string> &keep) {
  shown_ = std::make_shared<const Arrangement>(Arrange(listing_, options_));
  std::optional<std::size_t> selected;
  if (keep) {
    for (std::size_t row = 0; row < shown_->Count(); ++row) {
      if (shown_->RowAt(row).name == *keep) {
        selected = row;
        break;
      }
    }
  }
  selection_->Reset(selected);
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
  const auto selected = SelectedRow();
  if (!selected) {
    return std::nullopt;
  }
  return shown_->RowAt(*selected).name;
}

}  // namespace solibre::filechooser
