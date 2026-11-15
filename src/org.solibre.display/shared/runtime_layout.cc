#include "runtime_layout.h"

#include <cstdint>
#include <vector>

namespace solibre::display {

std::vector<LayoutEntry> RuntimeLayout(const LayoutIds &ids) {
  const DisplayIds &display = ids.display;
  constexpr std::uint32_t kRoot = 0;
  constexpr std::uint32_t kOpenFolder = 0755;
  constexpr std::uint32_t kGroupFolder = 0750;
  constexpr std::uint32_t kFileMode = 0644;
  constexpr std::uint32_t kAppsMode = 02750;
  constexpr std::uint32_t kWorkersMode = 02770;
  return {
      {kRuntimeFolder, EntryKind::kFolder, kRoot, kRoot, kOpenFolder},
      {kSeatFolder, EntryKind::kFolder, kRoot, display.gid, kGroupFolder},
      {kSocketPath, EntryKind::kSocket, kRoot, display.gid, kSocketMode},
      {kCoreFolder, EntryKind::kFolder, display.uid, display.gid, kOpenFolder},
      {kFrameTimesPath, EntryKind::kFile, display.uid, display.gid, kFileMode},
      {kAppsFolder, EntryKind::kFolder, display.uid, ids.app.gid, kAppsMode},
      {kWorkersFolder, EntryKind::kFolder, ids.worker.uid, display.gid,
       kWorkersMode, true},
  };
}

}  // namespace solibre::display
