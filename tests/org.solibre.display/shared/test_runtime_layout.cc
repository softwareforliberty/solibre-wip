// Covers: display-core R2, R9, R31
//
// The runtime folder's table as data: the entries, their owners and modes,
// and the paths both programs name.
#include "shared/runtime_layout.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "../../support/check.h"

// The values below are the spec's own: byte offsets and sizes, modes and
// flags.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DisplayIds;
using solibre::display::EntryKind;
using solibre::display::LayoutEntry;
using solibre::display::RuntimeLayout;

constexpr std::uint32_t kDisplayUid = 1234;
constexpr std::uint32_t kDisplayGid = 5678;
constexpr DisplayIds kIds{kDisplayUid, kDisplayGid};

void ExpectEntry(const LayoutEntry &entry, std::string_view path,
                 EntryKind kind, std::uint32_t uid, std::uint32_t gid,
                 std::uint32_t mode) {
  CHECK(entry.path == path);
  CHECK(entry.kind == kind);
  CHECK(entry.uid == uid);
  CHECK(entry.gid == gid);
  CHECK(entry.mode == mode);
}

void TestTheTableHasFiveEntriesInOrder() {
  const std::vector<LayoutEntry> layout = RuntimeLayout(kIds);
  CHECK(layout.size() == 5);
  if (layout.size() != 5) {
    return;
  }
  ExpectEntry(layout[0], "org.solibre.display", EntryKind::kFolder, 0, 0, 0755);
  ExpectEntry(layout[1], "org.solibre.display/seat", EntryKind::kFolder, 0,
              kDisplayGid, 0750);
  ExpectEntry(layout[2], "org.solibre.display/seat/socket", EntryKind::kSocket,
              0, kDisplayGid, 0660);
  ExpectEntry(layout[3], "org.solibre.display/core", EntryKind::kFolder,
              kDisplayUid, kDisplayGid, 0755);
  ExpectEntry(layout[4], "org.solibre.display/core/frame-times",
              EntryKind::kFile, kDisplayUid, kDisplayGid, 0644);
}

void TestOwnersFollowTheGivenIds() {
  const std::vector<LayoutEntry> layout = RuntimeLayout(DisplayIds{7, 8});
  CHECK(layout.size() == 5);
  if (layout.size() != 5) {
    return;
  }
  CHECK(layout[1].gid == 8);
  CHECK(layout[3].uid == 7);
  CHECK(layout[3].gid == 8);
  CHECK(layout[0].uid == 0);
  CHECK(layout[0].gid == 0);
}

void TestTheSocketsModeIsNamedAndIsItsRowsMode() {
  const std::vector<LayoutEntry> layout = RuntimeLayout(kIds);
  CHECK(layout.size() == 5);
  if (layout.size() == 5) {
    CHECK(layout[2].mode == solibre::display::kSocketMode);
  }
  CHECK(solibre::display::kSocketMode == 0660);
}

void TestTheNamedPathsAreRowsOfTheTable() {
  const std::vector<LayoutEntry> layout = RuntimeLayout(kIds);
  CHECK(layout.size() == 5);
  if (layout.size() != 5) {
    return;
  }
  CHECK(layout[0].path == solibre::display::kRuntimeFolder);
  CHECK(layout[1].path == solibre::display::kSeatFolder);
  CHECK(layout[2].path == solibre::display::kSocketPath);
  CHECK(layout[3].path == solibre::display::kCoreFolder);
  CHECK(layout[4].path == solibre::display::kFrameTimesPath);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheTableHasFiveEntriesInOrder();
  TestOwnersFollowTheGivenIds();
  TestTheSocketsModeIsNamedAndIsItsRowsMode();
  TestTheNamedPathsAreRowsOfTheTable();
  return check_status();
}
