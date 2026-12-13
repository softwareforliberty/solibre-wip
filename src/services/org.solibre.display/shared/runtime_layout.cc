#include "runtime_layout.h"

#include <cstdint>
#include <vector>

namespace solibre::display {

namespace {

constexpr std::uint32_t kRoot = 0;

}  // namespace

LayoutEntry SeatFolderEntry(const LayoutIds &ids) {
  // Set-group-id, so that a socket bound in it takes its group (no capability).
  constexpr std::uint32_t kSeatMode = 02750;
  return {kSeatFolder, EntryKind::kFolder, kRoot, ids.display.gid, kSeatMode};
}

std::vector<LayoutEntry> RuntimeLayout(const LayoutIds &ids) {
  const DisplayIds &display = ids.display;
  constexpr std::uint32_t kOpenFolder = 0755;
  constexpr std::uint32_t kFileMode = 0644;
  constexpr std::uint32_t kAppsMode = 02750;
  constexpr std::uint32_t kWorkersMode = 02770;
  return {
      {kRuntimeFolder, EntryKind::kFolder, kRoot, kRoot, kOpenFolder},
      SeatFolderEntry(ids),
      {kDeviceSocketPath, EntryKind::kSocket, kRoot, display.gid, kSocketMode},
      {kCoreFolder, EntryKind::kFolder, display.uid, display.gid, kOpenFolder},
      {kFrameTimesPath, EntryKind::kFile, display.uid, display.gid, kFileMode},
      {kAppsFolder, EntryKind::kFolder, display.uid, ids.app.gid, kAppsMode},
      {kWorkersFolder, EntryKind::kFolder, ids.worker.uid, display.gid,
       kWorkersMode},
  };
}

}  // namespace solibre::display
