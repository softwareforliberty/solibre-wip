// Covers: seat-helper-split R8
//
// The process helper's wait for `seat/`, over temporary folders: ready at
// once, ready after a wait, a link in its place, the wrong mode or owner, the
// time running out, and the errno of any other failure.
#include "sys/seat_wait.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <thread>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "kit/unique_fd.h"
#include "shared/runtime_layout.h"

// The values are the spec's own: a mode, and the times of its wait.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::LayoutEntry;
using solibre::display::WaitForSeat;
using solibre::kit::UniqueFd;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

namespace fs = std::filesystem;

constexpr std::string_view kSeat = "org.solibre.display/seat";
// `seat/`'s mode, 2750: set-group-id, `rwx` for the owner, `r-x` for the group.
constexpr fs::perms kSeatPerms = fs::perms::set_gid | fs::perms::owner_all |
                                 fs::perms::group_read | fs::perms::group_exec;
constexpr mode_t kSeatMode = 02750;
// The same without set-group-id, which is not the mode R8 asks for.
constexpr fs::perms kOtherPerms =
    fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec;
constexpr auto kShortWait = std::chrono::milliseconds(300);
constexpr auto kLongWait = std::chrono::seconds(30);
constexpr auto kLateMaker = std::chrono::milliseconds(150);

// The row of `seat/` as the test's own user and group would own it.
LayoutEntry SeatRow() {
  LayoutEntry row;
  row.path = kSeat;
  row.uid = ::getuid();
  row.gid = ::getgid();
  row.mode = kSeatMode;
  return row;
}

UniqueFd Machine(const ScratchTree &tree) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(tree.Root().c_str(), O_RDONLY | O_DIRECTORY));
}

// Makes `seat/` with `perms`.
void MakeSeat(const ScratchTree &tree, fs::perms perms) {
  tree.Dir("org.solibre.display");
  tree.Dir(std::string(kSeat));
  tree.SetMode(std::string(kSeat), perms);
}

void ExpectFails(const std::expected<void, int> &waited, int error) {
  CHECK(!waited.has_value());
  if (!waited) {
    CHECK(waited.error() == error);
  }
}

void TestAFolderWithItsOwnerGroupAndModeIsReadyAtOnce(const ScratchTree &tree) {
  MakeSeat(tree, kSeatPerms);
  const UniqueFd machine = Machine(tree);
  CHECK(WaitForSeat(machine.Get(), SeatRow(), kShortWait).has_value());
}

void TestAFolderMadeDuringTheWaitIsReady(const ScratchTree &tree) {
  const UniqueFd machine = Machine(tree);
  std::thread maker([&tree] {
    std::this_thread::sleep_for(kLateMaker);
    MakeSeat(tree, kSeatPerms);
  });
  const auto waited = WaitForSeat(machine.Get(), SeatRow(), kLongWait);
  maker.join();
  CHECK(waited.has_value());
}

void TestALinkInItsPlaceIsNotReady(const ScratchTree &tree) {
  tree.Dir("org.solibre.display");
  tree.Dir("elsewhere");
  tree.SetMode("elsewhere", kSeatPerms);
  tree.Link(std::string(kSeat), tree.Root() + "/elsewhere");
  const UniqueFd machine = Machine(tree);
  ExpectFails(WaitForSeat(machine.Get(), SeatRow(), kShortWait), ETIMEDOUT);
}

void TestAFileInItsPlaceIsNotReady(const ScratchTree &tree) {
  tree.Dir("org.solibre.display");
  tree.File(std::string(kSeat));
  const UniqueFd machine = Machine(tree);
  ExpectFails(WaitForSeat(machine.Get(), SeatRow(), kShortWait), ETIMEDOUT);
}

void TestAnotherModeIsNotReady(const ScratchTree &tree) {
  MakeSeat(tree, kOtherPerms);
  const UniqueFd machine = Machine(tree);
  ExpectFails(WaitForSeat(machine.Get(), SeatRow(), kShortWait), ETIMEDOUT);
}

void TestAnotherOwnerOrGroupIsNotReady(const ScratchTree &tree) {
  MakeSeat(tree, kSeatPerms);
  const UniqueFd machine = Machine(tree);
  LayoutEntry other_owner = SeatRow();
  other_owner.uid += 1;
  ExpectFails(WaitForSeat(machine.Get(), other_owner, kShortWait), ETIMEDOUT);
  LayoutEntry other_group = SeatRow();
  other_group.gid += 1;
  ExpectFails(WaitForSeat(machine.Get(), other_group, kShortWait), ETIMEDOUT);
}

void TestTheWaitEndsWhenItsTimeIsUp(const ScratchTree &tree) {
  const UniqueFd machine = Machine(tree);
  const auto start = std::chrono::steady_clock::now();
  ExpectFails(WaitForSeat(machine.Get(), SeatRow(), kShortWait), ETIMEDOUT);
  const auto waited = std::chrono::steady_clock::now() - start;
  CHECK(waited >= kShortWait);
  CHECK(waited < kShortWait * 4);
}

void TestAnotherFailureGivesItsErrnoAtOnce(const ScratchTree &tree) {
  tree.File("org.solibre.display");
  const UniqueFd machine = Machine(tree);
  // A file where the folder of `seat/` should be: ENOTDIR, not a wait.
  ExpectFails(WaitForSeat(machine.Get(), SeatRow(), kLongWait), ENOTDIR);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestAFolderWithItsOwnerGroupAndModeIsReadyAtOnce,
       TestAFolderMadeDuringTheWaitIsReady, TestALinkInItsPlaceIsNotReady,
       TestAFileInItsPlaceIsNotReady, TestAnotherModeIsNotReady,
       TestAnotherOwnerOrGroupIsNotReady, TestTheWaitEndsWhenItsTimeIsUp,
       TestAnotherFailureGivesItsErrnoAtOnce});
  return check_status();
}
