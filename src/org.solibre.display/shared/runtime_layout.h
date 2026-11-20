// The runtime folder of the display, as data: what each entry is, who owns
// it and its mode. Both programs name its paths from here: the helper makes
// the folders and the socket, the core writes the frame times. Pure.
#ifndef SOLIBRE_DISPLAY_SHARED_RUNTIME_LAYOUT_H_
#define SOLIBRE_DISPLAY_SHARED_RUNTIME_LAYOUT_H_

#include <cstdint>
#include <string_view>
#include <vector>

namespace solibre::display {

/// Paths relative to the machine runtime folder.
inline constexpr std::string_view kRuntimeFolder = "org.solibre.display";
inline constexpr std::string_view kSeatFolder = "org.solibre.display/seat";
/// The seat helper's socket, until it is removed (seat-helper-split).
inline constexpr std::string_view kSocketPath =
    "org.solibre.display/seat/socket";
/// The two helpers' sockets (seat-helper-split, Runtime folder).
inline constexpr std::string_view kDeviceSocketPath =
    "org.solibre.display/seat/devices";
inline constexpr std::string_view kProcessSocketPath =
    "org.solibre.display/seat/processes";
inline constexpr std::string_view kCoreFolder = "org.solibre.display/core";
inline constexpr std::string_view kFrameTimesPath =
    "org.solibre.display/core/frame-times";
/// The file the core writes its window list to (display-core's table row).
inline constexpr std::string_view kWindowsPath =
    "org.solibre.display/core/windows";
/// The app socket's folder, which the helper makes and the core binds in.
inline constexpr std::string_view kAppsFolder = "org.solibre.display/apps";
inline constexpr std::string_view kAppSocketPath =
    "org.solibre.display/apps/socket";
/// The workers' folder, which the helper makes and empties: each worker binds
/// its reconnect socket `<pid>` in it.
inline constexpr std::string_view kWorkersFolder =
    "org.solibre.display/workers";

/// The helper socket's mode: its owner and group may use it.
inline constexpr std::uint32_t kSocketMode = 0660;

enum class EntryKind { kFolder, kSocket, kFile };

struct LayoutEntry {
  std::string_view path;
  EntryKind kind = EntryKind::kFolder;
  std::uint32_t uid = 0;
  std::uint32_t gid = 0;
  std::uint32_t mode = 0;
  /// A folder the helper empties each time it makes it (R14).
  bool emptied = false;
};

/// The user and group `display` runs as.
struct DisplayIds {
  std::uint32_t uid = 0;
  std::uint32_t gid = 0;
};

/// The ids of the three identities the table names.
struct LayoutIds {
  DisplayIds display;
  DisplayIds worker;
  DisplayIds app;
};

/// The rows of the spec's runtime folder table that the device helper makes,
/// a parent before its children. The entries the core and the workers bind or
/// write (`apps/socket`, `workers/<pid>`, `core/windows`) are named above only.
std::vector<LayoutEntry> RuntimeLayout(const LayoutIds &ids);

/// The row of `seat/`, which `RuntimeLayout` holds and the process helper
/// waits for (R8).
LayoutEntry SeatFolderEntry(const LayoutIds &ids);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_RUNTIME_LAYOUT_H_
