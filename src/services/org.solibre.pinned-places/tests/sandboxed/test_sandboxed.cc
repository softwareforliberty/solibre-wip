// Covers: pinned-folders R20
//
// The service's syscall rules, entered for real in a child process: its
// `socket` call makes a unix socket and no other family, the call of any other
// family killing the child with SIGSYS. This kind is built without the
// sanitizers, whose runtimes make calls the list does not hold, and bound at
// the start so that no symbol is resolved after the sandbox.
#include <signal.h>  // NOLINT(modernize-deprecated-headers): SIGSYS is POSIX.
#include <sys/socket.h>
#include <unistd.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/child_process.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "service/sys/sandbox.h"

// The waits are a case's own: kWaits of kWaitMs milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::testing::WaitForChild;

constexpr int kWaits = 50;
constexpr int kWaitMs = 100;
// How a child ends when the sandbox could not be entered.
constexpr int kNotEntered = 20;
// How a child ends when the call it made failed.
constexpr int kCallFailed = 21;

// Forks a child that enters the rules, makes a socket of `family`, and ends
// with 0 when it was made. How the child ended: its exit status, or -signal.
int SocketOfFamilyInChild(int family) {
  const ::pid_t child = ::fork();
  if (child == 0) {
    if (!solibre::pinned_places::EnterSyscallRules().has_value()) {
      ::_exit(kNotEntered);
    }
    ::_exit(::socket(family, SOCK_STREAM, 0) >= 0 ? 0 : kCallFailed);
  }
  return WaitForChild(child, kWaits, kWaitMs);
}

void TestAUnixSocketIsMade() { Expect(SocketOfFamilyInChild(AF_UNIX) == 0); }

void TestASocketOfAnotherFamilyKillsTheProcessWithSigsys() {
  Expect(SocketOfFamilyInChild(AF_INET) == -SIGSYS);
  Expect(SocketOfFamilyInChild(AF_INET6) == -SIGSYS);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAUnixSocketIsMade();
  TestASocketOfAnotherFamilyKillsTheProcessWithSigsys();
  return check_status();
}
