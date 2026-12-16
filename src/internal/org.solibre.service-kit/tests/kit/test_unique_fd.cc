// Covers: toolkit-parts R59
//
// The owned descriptor the display, the services and udev share: it closes
// what it owns, holds none by default, moves, resets and gives up.
#include "kit/unique_fd.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <utility>

#include "../../../../../tests/support/check.h"

// The descriptors are the cases' own, the standard input's duplicates.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
namespace {

using solibre::kit::UniqueFd;

void TestUniqueFdClosesWhatItOwns() {
  const int raw = ::dup(STDIN_FILENO);
  CHECK(raw >= 0);
  {
    const UniqueFd owned(raw);
    CHECK(owned.Valid());
    CHECK(owned.Get() == raw);
  }
  CHECK(::fcntl(raw, F_GETFD) == -1);
  CHECK(errno == EBADF);
}

void TestUniqueFdHoldsNoneByDefault() {
  const UniqueFd empty;
  CHECK(!empty.Valid());
  CHECK(empty.Get() == -1);
}

void TestUniqueFdMovesItsDescriptor() {
  UniqueFd first(::dup(STDIN_FILENO));
  const int raw = first.Get();
  UniqueFd second(std::move(first));
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  const bool first_emptied = !first.Valid();
  CHECK(first_emptied);
  CHECK(second.Get() == raw);
  UniqueFd third;
  third = std::move(second);
  CHECK(third.Get() == raw);
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  const bool second_emptied = !second.Valid();
  CHECK(second_emptied);
  CHECK(::fcntl(raw, F_GETFD) != -1);
}

void TestUniqueFdResetClosesTheOldDescriptor() {
  UniqueFd owned(::dup(STDIN_FILENO));
  const int raw = owned.Get();
  const int other = ::dup(STDIN_FILENO);
  owned.Reset(other);
  CHECK(::fcntl(raw, F_GETFD) == -1);
  CHECK(owned.Get() == other);
}

void TestUniqueFdReleaseGivesUpTheDescriptor() {
  UniqueFd owned(::dup(STDIN_FILENO));
  const int raw = owned.Release();
  CHECK(!owned.Valid());
  CHECK(::fcntl(raw, F_GETFD) != -1);
  ::close(raw);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-pro-type-vararg)

int main() {
  TestUniqueFdClosesWhatItOwns();
  TestUniqueFdHoldsNoneByDefault();
  TestUniqueFdMovesItsDescriptor();
  TestUniqueFdResetClosesTheOldDescriptor();
  TestUniqueFdReleaseGivesUpTheDescriptor();
  return check_status();
}
