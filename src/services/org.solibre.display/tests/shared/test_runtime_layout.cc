// Covers: display-core R2, R9, R31; scene-workers R14;
// Covers: seat-helper-split R2, R8
//
// The runtime folder's table as data: the entries, their owners and modes,
// and the paths both programs name.
#include "shared/runtime_layout.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"

// The values below are the spec's own: byte offsets and sizes, modes and
// flags.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DisplayIds;
using solibre::display::EntryKind;
using solibre::display::LayoutEntry;
using solibre::display::LayoutIds;
using solibre::display::RuntimeLayout;
using solibre::display::SeatFolderEntry;

constexpr std::uint32_t kDisplayUid = 1234;
constexpr std::uint32_t kDisplayGid = 5678;
constexpr std::uint32_t kWorkerUid = 2345;
constexpr std::uint32_t kWorkerGid = 6789;
constexpr std::uint32_t kAppUid = 3456;
constexpr std::uint32_t kAppGid = 7890;
constexpr LayoutIds kIds{.display = {.uid = kDisplayUid, .gid = kDisplayGid},
                         .worker = {.uid = kWorkerUid, .gid = kWorkerGid},
                         .app = {.uid = kAppUid, .gid = kAppGid}};

void ExpectEntry(const LayoutEntry &entry, std::string_view path,
                 EntryKind kind, std::uint32_t uid, std::uint32_t gid,
                 std::uint32_t mode) {
  CHECK(entry.path == path);
  CHECK(entry.kind == kind);
  CHECK(entry.uid == uid);
  CHECK(entry.gid == gid);
  CHECK(entry.mode == mode);
}

void ExpectOwner(const LayoutEntry &entry, std::uint32_t uid,
                 std::uint32_t gid) {
  CHECK(entry.uid == uid);
  CHECK(entry.gid == gid);
}

void TestTheTableHasSevenEntriesInOrder() {
  const std::vector<LayoutEntry> layout = RuntimeLayout(kIds);
  CHECK(layout.size() == 7);
  if (layout.size() != 7) {
    return;
  }
  ExpectEntry(layout[0], "org.solibre.display", EntryKind::kFolder, 0, 0, 0755);
  ExpectEntry(layout[1], "org.solibre.display/seat", EntryKind::kFolder, 0,
              kDisplayGid, 02750);
  ExpectEntry(layout[2], "org.solibre.display/seat/devices", EntryKind::kSocket,
              0, kDisplayGid, 0660);
  ExpectEntry(layout[3], "org.solibre.display/core", EntryKind::kFolder,
              kDisplayUid, kDisplayGid, 0755);
  ExpectEntry(layout[4], "org.solibre.display/core/frame-times",
              EntryKind::kFile, kDisplayUid, kDisplayGid, 0644);
  ExpectEntry(layout[5], "org.solibre.display/apps", EntryKind::kFolder,
              kDisplayUid, kAppGid, 02750);
  ExpectEntry(layout[6], "org.solibre.display/workers", EntryKind::kFolder,
              kWorkerUid, kDisplayGid, 02770);
}

void TestTheOwnersFollowTheGivenIds() {
  const std::vector<LayoutEntry> layout =
      RuntimeLayout({.display = DisplayIds{.uid = 7, .gid = 8},
                     .worker = DisplayIds{.uid = 9, .gid = 10},
                     .app = DisplayIds{.uid = 11, .gid = 12}});
  CHECK(layout.size() == 7);
  if (layout.size() != 7) {
    return;
  }
  ExpectOwner(layout[1], 0, 8);
  ExpectOwner(layout[3], 7, 8);
  ExpectOwner(layout[5], 7, 12);
  ExpectOwner(layout[6], 9, 8);
}

void TestTheTwoSocketPathsAreInSeat() {
  CHECK(solibre::display::kDeviceSocketPath ==
        "org.solibre.display/seat/devices");
  CHECK(solibre::display::kProcessSocketPath ==
        "org.solibre.display/seat/processes");
  const std::vector<LayoutEntry> layout = RuntimeLayout(kIds);
  CHECK(layout.size() == 7);
  if (layout.size() == 7) {
    CHECK(layout[2].path == solibre::display::kDeviceSocketPath);
    CHECK(layout[2].mode == solibre::display::kSocketMode);
  }
}

void TestSeatFolderEntryIsTheSeatRowOfTheTable() {
  const LayoutEntry entry = SeatFolderEntry(kIds);
  ExpectEntry(entry, "org.solibre.display/seat", EntryKind::kFolder, 0,
              kDisplayGid, 02750);
  CHECK(entry.path == solibre::display::kSeatFolder);
  const std::vector<LayoutEntry> layout = RuntimeLayout(kIds);
  CHECK(layout.size() == 7);
  if (layout.size() == 7) {
    ExpectEntry(layout[1], entry.path, entry.kind, entry.uid, entry.gid,
                entry.mode);
  }
  const LayoutEntry other =
      SeatFolderEntry({.display = DisplayIds{.uid = 7, .gid = 8},
                       .worker = DisplayIds{.uid = 9, .gid = 10},
                       .app = DisplayIds{.uid = 11, .gid = 12}});
  ExpectOwner(other, 0, 8);
}

void TestTheOtherPathsBothProgramsNameAreFixed() {
  CHECK(solibre::display::kAppsFolder == "org.solibre.display/apps");
  CHECK(solibre::display::kAppSocketPath == "org.solibre.display/apps/socket");
  CHECK(solibre::display::kWorkersFolder == "org.solibre.display/workers");
  CHECK(solibre::display::kWindowsPath == "org.solibre.display/core/windows");
  CHECK(solibre::display::kAppsRecordPath == "org.solibre.display/core/apps");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheTableHasSevenEntriesInOrder();
  TestTheOwnersFollowTheGivenIds();
  TestTheTwoSocketPathsAreInSeat();
  TestSeatFolderEntryIsTheSeatRowOfTheTable();
  TestTheOtherPathsBothProgramsNameAreFixed();
  return check_status();
}
