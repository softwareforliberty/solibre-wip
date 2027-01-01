#include "window_records.h"
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include "files_app.h"
#include "system_ports.h"
// jscpd:ignore-end

namespace solibre::files {

WindowRecords::WindowRecords(WindowStore &store, fileoperations::Places places)
    : store_(&store), places_(std::move(places)), kept_(store.Load()) {}

bool WindowRecords::ShowsFolder(fileoperations::FolderSource &folders,
                                const std::string &path) {
  // Counting opens the folder without following a link, so a file, a link or
  // a folder that can't be read fails (files-whole-filesystem R9).
  // A limit of 0 stops the count after the first entry: that is enough.
  constexpr std::size_t kStopAfterFirstEntry = 0;
  return fileoperations::IsRootOrPlain(path) &&
         folders.Count(path, true, kStopAfterFirstEntry).has_value();
}

WindowRecord WindowRecords::Fresh() const {
  return {.folder = places_.home,
          .column = filechooser::Column::kName,
          .descending = false,
          .hidden = false};
}

std::vector<WindowRecord> WindowRecords::Start(
    fileoperations::FolderSource &folders) {
  pending_ = kept_;
  pending_.resize(std::min(pending_.size(), kMostWindowRecords));
  for (WindowRecord &record : pending_) {
    if (!ShowsFolder(folders, record.folder)) {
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
      fileoperations::Printable(record.folder) != record.folder) {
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
