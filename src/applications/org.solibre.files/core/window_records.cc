#include "window_records.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"
#include "files_app.h"
#include "path_text.h"
#include "system_ports.h"

namespace solibre::files {

WindowRecords::WindowRecords(WindowStore &store, Places places)
    : store_(&store), places_(std::move(places)), kept_(store.Load()) {}

bool WindowRecords::ShowsFolder(FileSystem &files,
                                const std::string &path) const {
  if (!IsPlain(path) || !AtOrBelow(path, places_.home)) {
    return false;
  }
  const auto described = files.Describe(path);
  return described && described->entry.kind == Kind::kFolder;
}

WindowRecord WindowRecords::Fresh() const {
  return {.folder = places_.home,
          .column = Column::kName,
          .descending = false,
          .hidden = false};
}

std::vector<WindowRecord> WindowRecords::Start(FileSystem &files) {
  pending_ = kept_;
  pending_.resize(std::min(pending_.size(), kMostWindowRecords));
  for (WindowRecord &record : pending_) {
    if (!ShowsFolder(files, record.folder)) {
      record.folder = places_.home;
    }
  }
  if (pending_.empty()) {
    pending_.push_back(Fresh());
  }
  return pending_;
}

bool WindowRecords::Opened(WindowId window) {
  if (opened_ >= kMostWindowRecords) {
    return false;
  }
  ++opened_;
  WindowRecord record = Fresh();
  if (!pending_.empty()) {
    record = pending_.front();
    pending_.erase(pending_.begin());
  }
  recorded_.emplace_back(window, std::move(record));
  // The windows Start gave are kept at once together, once they are all open.
  if (pending_.empty()) {
    Keep();
  }
  return true;
}

void WindowRecords::Changed(WindowId window, WindowRecord record) {
  const auto found = std::ranges::find(
      recorded_, window, &std::pair<WindowId, WindowRecord>::first);
  if (found == recorded_.end()) {
    return;
  }
  if (record.folder.size() > kMostRecordedBytes ||
      Printable(record.folder) != record.folder) {
    record.folder = places_.home;
  }
  found->second = std::move(record);
  Keep();
}

void WindowRecords::Closed(WindowId window) {
  if (stopped_) {
    return;
  }
  if (std::erase_if(recorded_, [window](const auto &each) {
        return each.first == window;
      }) > 0) {
    Keep();
  }
}

void WindowRecords::Keep() {
  std::vector<WindowRecord> records;
  records.reserve(recorded_.size());
  for (const auto &[window, record] : recorded_) {
    records.push_back(record);
  }
  if (records != kept_) {
    kept_ = records;
    store_->Store(std::move(records));
  }
}

}  // namespace solibre::files
