#include "runtime_layout.h"

#include <cstdint>
#include <vector>

namespace solibre::display {

std::vector<LayoutEntry> RuntimeLayout(DisplayIds display) {
  constexpr std::uint32_t kRoot = 0;
  constexpr std::uint32_t kOpenFolder = 0755;
  constexpr std::uint32_t kGroupFolder = 0750;
  constexpr std::uint32_t kSocketMode = 0660;
  constexpr std::uint32_t kFileMode = 0644;
  return {
      {kRuntimeFolder, EntryKind::kFolder, kRoot, kRoot, kOpenFolder},
      {kSeatFolder, EntryKind::kFolder, kRoot, display.gid, kGroupFolder},
      {kSocketPath, EntryKind::kSocket, kRoot, display.gid, kSocketMode},
      {kCoreFolder, EntryKind::kFolder, display.uid, display.gid, kOpenFolder},
      {kFrameTimesPath, EntryKind::kFile, display.uid, display.gid, kFileMode},
  };
}

}  // namespace solibre::display
