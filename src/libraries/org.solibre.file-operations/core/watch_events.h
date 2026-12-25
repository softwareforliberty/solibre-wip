// R2's table: what an inotify event on a watched file means, given what the
// file and its last path now are. Pure.
#ifndef SOLIBRE_FILE_OPERATIONS_CORE_WATCH_EVENTS_H_
#define SOLIBRE_FILE_OPERATIONS_CORE_WATCH_EVENTS_H_

#include <cstdint>
#include <optional>

#include <solibre/file-operations/watcher.h>

namespace solibre::fileoperations {

/// inotify's event bits as the system defines them, so this layer names no
/// system header.
inline constexpr std::uint32_t kEventModify = 0x2;
inline constexpr std::uint32_t kEventAttrib = 0x4;
inline constexpr std::uint32_t kEventCloseWrite = 0x8;
inline constexpr std::uint32_t kEventMoveSelf = 0x800;
inline constexpr std::uint32_t kEventQueueOverflow = 0x4000;

/// What is known of the file when an event comes.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values.
struct WatchFacts {
  /// The file's link count now.
  std::uint64_t links = 1;
  /// Whether a file is at the file's last path.
  bool file_at_last_path = false;
  /// Whether an `IN_MODIFY` came since the watch was made or last reported.
  bool modified = false;
  /// Whether this file's deletion was already reported.
  bool gone_reported = false;
  /// After an overflow: whether the file's path now differs from the last.
  bool path_differs = false;
  /// After an overflow: whether the file's modification time or size
  /// differs from those of its last report.
  bool times_differ = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The report an event gives, or none.
[[nodiscard]] std::optional<WatchReport::Kind> Decide(std::uint32_t mask,
                                                      const WatchFacts &facts);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_CORE_WATCH_EVENTS_H_
