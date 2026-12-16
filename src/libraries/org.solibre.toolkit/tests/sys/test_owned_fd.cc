// Covers: toolkit-parts R59
//
// The public owned descriptor: it closes what it holds when destroyed, moves
// without copying, and gives its descriptor up.
#include <solibre/toolkit/owned_fd.h>

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <type_traits>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The descriptors are the cases' own, the standard input's duplicates.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,cppcoreguidelines-pro-type-vararg)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::OwnedFd;

static_assert(!std::is_copy_constructible_v<OwnedFd>);
static_assert(!std::is_copy_assignable_v<OwnedFd>);
static_assert(std::is_nothrow_move_constructible_v<OwnedFd>);
static_assert(std::is_nothrow_move_assignable_v<OwnedFd>);

bool IsOpen(int fd) { return ::fcntl(fd, F_GETFD) != -1; }

void TestAnOwnedDescriptorIsClosedWhenItIsDestroyed() {
  const int raw = ::dup(STDIN_FILENO);
  Expect(raw >= 0);
  {
    const OwnedFd owned(raw);
    Expect(owned.Valid());
    Expect(owned.Get() == raw);
    Expect(IsOpen(raw));
  }
  Expect(::fcntl(raw, F_GETFD) == -1 && errno == EBADF);
}

void TestNothingIsHeldByDefault() {
  const OwnedFd empty;
  Expect(!empty.Valid());
  Expect(empty.Get() == -1);
}

void TestAMoveTakesTheDescriptorAndLeavesNone() {
  OwnedFd first(::dup(STDIN_FILENO));
  const int raw = first.Get();
  OwnedFd second(std::move(first));
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  Expect(!first.Valid());
  Expect(second.Get() == raw);
  OwnedFd third;
  third = std::move(second);
  Expect(third.Get() == raw);
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  Expect(!second.Valid());
  Expect(IsOpen(raw));
}

void TestAMoveOverAnOwnedDescriptorClosesTheOldOne() {
  OwnedFd target(::dup(STDIN_FILENO));
  const int old = target.Get();
  OwnedFd source(::dup(STDIN_FILENO));
  const int moved = source.Get();
  target = std::move(source);
  Expect(::fcntl(old, F_GETFD) == -1 && errno == EBADF);
  Expect(target.Get() == moved && IsOpen(moved));
}

void TestResetClosesTheOldDescriptorAndHoldsTheNewOne() {
  OwnedFd owned(::dup(STDIN_FILENO));
  const int raw = owned.Get();
  const int other = ::dup(STDIN_FILENO);
  owned.Reset(other);
  Expect(::fcntl(raw, F_GETFD) == -1 && errno == EBADF);
  Expect(owned.Get() == other);
  owned.Reset();
  Expect(!owned.Valid());
  Expect(::fcntl(other, F_GETFD) == -1 && errno == EBADF);
}

void TestReleaseGivesTheDescriptorUpOpen() {
  OwnedFd owned(::dup(STDIN_FILENO));
  const int raw = owned.Release();
  Expect(!owned.Valid());
  Expect(IsOpen(raw));
  ::close(raw);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,cppcoreguidelines-pro-type-vararg)

int main() {
  TestAnOwnedDescriptorIsClosedWhenItIsDestroyed();
  TestNothingIsHeldByDefault();
  TestAMoveTakesTheDescriptorAndLeavesNone();
  TestAMoveOverAnOwnedDescriptorClosesTheOldOne();
  TestResetClosesTheOldDescriptorAndHoldsTheNewOne();
  TestReleaseGivesTheDescriptorUpOpen();
  return check_status();
}
