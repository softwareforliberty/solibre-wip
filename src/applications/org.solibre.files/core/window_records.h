// The remembered windows (files-app R29): which folder windows Files opens at
// its start and how the record follows each window's changes. Pure.
#ifndef SOLIBRE_FILES_CORE_WINDOW_RECORDS_H_
#define SOLIBRE_FILES_CORE_WINDOW_RECORDS_H_

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include "files_app.h"
#include "system_ports.h"

namespace solibre::files {

/// The most windows remembered: the first this many opened.
inline constexpr std::size_t kMostWindowRecords = 8;

/// The most bytes of a remembered folder's path; a longer one is remembered as
/// the home folder.
inline constexpr std::size_t kMostRecordedBytes = 1024;

class WindowRecords {
 public:
  /// Records kept in `store`, for windows on `places`' home folder. `store`
  /// outlives it.
  WindowRecords(WindowStore &store, fileoperations::Places places);

  /// The records to open a window for, in order: those the store holds, the
  /// first 8, each with its folder checked through `files`: a folder that
  /// isn't the home folder or below it, or isn't a folder, becomes the home
  /// folder. With none, one record on the home folder. Each is then given to
  /// the next window `Opened` is told of.
  [[nodiscard]] std::vector<WindowRecord> Start(
      fileoperations::FileSystem &files);

  /// A folder window opens. The first 8 opened are recorded, the first ones
  /// with the records `Start` gave and the later ones on the home folder with
  /// the default sort; false for a window that isn't recorded.
  [[nodiscard]] bool Opened(WindowId window);

  /// The recorded `window` shows another folder, or is sorted or shows hidden
  /// entries otherwise. A path over 1,024 bytes or not valid UTF-8 is
  /// recorded as the home folder. An unrecorded window is ignored.
  void Changed(WindowId window, WindowRecord record);

  /// The user closed the recorded `window`, which leaves its record out. Does
  /// nothing after `Stop`.
  void Closed(WindowId window);

  /// Files is quitting: the windows' closes leave the records as they are.
  void Stop() { stopped_ = true; }

 private:
  // Whether `path` is a folder Files may show: the home folder or below it.
  [[nodiscard]] bool ShowsFolder(fileoperations::FileSystem &files,
                                 const std::string &path) const;
  // The default record of a new window, on the home folder.
  [[nodiscard]] WindowRecord Fresh() const;
  // Gives the store the records of the recorded windows, when they differ from
  // what it holds.
  void Keep();

  WindowStore *store_;
  fileoperations::Places places_;
  std::vector<WindowRecord> pending_;
  std::vector<std::pair<WindowId, WindowRecord>> recorded_;
  std::vector<WindowRecord> kept_;
  std::size_t opened_ = 0;
  bool stopped_ = false;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_WINDOW_RECORDS_H_
