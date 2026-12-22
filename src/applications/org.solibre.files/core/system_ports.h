// What Files needs of the world besides the file-operations library's ports
// (files-app R29, R33): the remembered windows. The edge implements them; the
// core and its tests do not touch the system.
#ifndef SOLIBRE_FILES_CORE_SYSTEM_PORTS_H_
#define SOLIBRE_FILES_CORE_SYSTEM_PORTS_H_

#include <string>
#include <vector>

#include <solibre/file-chooser/listing.h>

namespace solibre::files {

/// A remembered window: the folder it showed and its sort and hidden setting
/// (R29).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the config edge keeps and a window reads.
struct WindowRecord {
  std::string folder;
  filechooser::Column column = filechooser::Column::kName;
  bool descending = false;
  bool hidden = false;

  bool operator==(const WindowRecord &other) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
/// What keeps the remembered windows.
class WindowStore {
 public:
  WindowStore() = default;
  WindowStore(const WindowStore &) = delete;
  WindowStore &operator=(const WindowStore &) = delete;
  WindowStore(WindowStore &&) = delete;
  WindowStore &operator=(WindowStore &&) = delete;
  virtual ~WindowStore() = default;

  /// The records last heard or stored, in order: a plain read.
  [[nodiscard]] virtual std::vector<WindowRecord> Load() = 0;
  /// Keeps `records`, at most 8.
  virtual void Store(std::vector<WindowRecord> records) = 0;
};
// jscpd:ignore-end

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_SYSTEM_PORTS_H_
