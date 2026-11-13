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
inline constexpr std::string_view kSocketPath =
    "org.solibre.display/seat/socket";
inline constexpr std::string_view kCoreFolder = "org.solibre.display/core";
inline constexpr std::string_view kFrameTimesPath =
    "org.solibre.display/core/frame-times";

/// The helper socket's mode: its owner and group may use it.
inline constexpr std::uint32_t kSocketMode = 0660;

enum class EntryKind { kFolder, kSocket, kFile };

struct LayoutEntry {
  std::string_view path;
  EntryKind kind = EntryKind::kFolder;
  std::uint32_t uid = 0;
  std::uint32_t gid = 0;
  std::uint32_t mode = 0;
};

/// The user and group `display` runs as.
struct DisplayIds {
  std::uint32_t uid = 0;
  std::uint32_t gid = 0;
};

/// The spec's runtime folder table, a parent before its children.
std::vector<LayoutEntry> RuntimeLayout(DisplayIds display);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_RUNTIME_LAYOUT_H_
