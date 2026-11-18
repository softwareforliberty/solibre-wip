// Covers: scene-workers R21, R22, R26, R33
//
// The worker's sandboxed session, in a child process under the real
// allow-list and as a user with no privileges: a window drawn into shared
// buffers, a redraw on `variant`, a reconnect that rescales and so makes new
// memfds and sizes new faces after the sandbox, the end of the app, and the
// calls the argument rule kills. This kind is built without the sanitizers,
// whose runtimes make calls the list does not hold.
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>
#include <expected>
#include <string>
#include <utility>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../scratch_tree.h"
#include "../../seat-helper/sys/socket_client.h"
#include "../sys/script.h"
#include "core/worker.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "shared/unique_fd.h"
#include "sys/buffers.h"
#include "sys/core_channel.h"
#include "sys/driver.h"
#include "sys/loop.h"
#include "sys/output.h"
#include "sys/process.h"
#include "sys/reconnect.h"
#include "sys/sandbox.h"

// The ids, sizes and statuses are the cases' own, and `syscall` is variadic in
// its C declaration: the calls are the allow-list's to judge.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::Buffers;
using solibre::display::ConnectWithLimit;
using solibre::display::CoreChannel;
using solibre::display::Driver;
using solibre::display::EnterSandbox;
using solibre::display::Loop;
using solibre::display::Output;
using solibre::display::PrintLine;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::UniqueFd;
using solibre::display::Worker;
using solibre::display::testing::Expect;
using solibre::display::testing::Is;
using solibre::display::testing::MakeSocketPair;
using solibre::display::testing::NextToCore;
using solibre::display::testing::SendHandshake;
using solibre::display::testing::SendTo;
using solibre::display::testing::SocketPair;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// The user a sandboxed child runs as when the test runs as root.
constexpr ::uid_t kNobody = 65534;
// How long a case waits for the worker's next message, in 100 ms waits.
constexpr int kWaits = 30;
constexpr int kWaitMs = 100;

// The unprivileged user and no core file, as the helper starts a worker.
void DropPrivileges() {
  const struct rlimit none {
    0, 0
  };
  ::setrlimit(RLIMIT_CORE, &none);
  if (::geteuid() == 0) {
    if (::setgroups(0, nullptr) != 0 || ::setgid(kNobody) != 0 ||
        ::setuid(kNobody) != 0) {
      ::_exit(14);
    }
  }
}

// The worker's own order (R21), over its real parts, in the child: the first
// handshake, the loop's watches, the sandbox, then the loop. It never returns.
[[noreturn]] void RunWorker(SocketPair app, SocketPair core, int listener,
                            ::uid_t display_uid) {
  app.peer.Reset();
  core.peer.Reset();
  CoreChannel channel;
  channel.Use(std::move(core.mine));
  Buffers buffers(channel);
  Output output(std::move(app.mine), channel, buffers);
  Worker worker(output);
  Driver driver(worker, output, channel, PrintLine);
  if (!driver.Start()) {
    ::_exit(10);
  }
  auto epoll = solibre::display::MakeEpoll();
  if (!epoll) {
    ::_exit(11);
  }
  Loop loop(*std::move(epoll), channel, driver);
  driver.Attach(loop, listener, display_uid);
  if (!loop.WatchApp(output.AppFd()) || !loop.WatchCore() ||
      !loop.WatchListener(listener)) {
    ::_exit(12);
  }
  DropPrivileges();
  if (!EnterSandbox()) {
    ::_exit(13);
  }
  ::_exit(loop.Run());
}

// The next message of the type the worker sent on the descriptor, waiting for
// it and passing over the others.
template <typename Type>
bool Await(int fd) {
  for (int waited = 0; waited < kWaits; ++waited) {
    while (const auto message = NextToCore(fd)) {
      if (Is<Type>(message)) {
        return true;
      }
    }
    pollfd poll_fd{.fd = fd, .events = POLLIN, .revents = 0};
    ::poll(&poll_fd, 1, kWaitMs);
  }
  return false;
}

// How a child ended: its exit status, or -signal. A child still running after
// the wait is killed, so that a failure is reported and never hangs.
int Wait(::pid_t child) {
  // A child that was never started is nobody's: waitpid(-1) and kill(-1) would
  // reap and signal every process there is.
  Expect(child > 0);
  if (child <= 0) {
    return -1;
  }
  int status = 0;
  ::pid_t done = 0;
  for (int waited = 0; waited < kWaits && done == 0; ++waited) {
    done = ::waitpid(child, &status, WNOHANG);
    if (done == 0) {
      ::usleep(kWaitMs * 1000);
    }
  }
  if (done == 0) {
    ::kill(child, SIGKILL);
    ::waitpid(child, &status, 0);
  }
  Expect(done == child);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
}

void TestASandboxedWorkerDrawsRedrawsRescalesAndEnds(const ScratchTree &tree) {
  SocketPair app = MakeSocketPair();
  SocketPair core = MakeSocketPair();
  const auto listener =
      solibre::display::BindReconnect(tree.Root(), ::getpid());
  Expect(listener.has_value());
  if (!listener) {
    return;
  }
  SendHandshake(core.peer.Get(), true);
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    RunWorker(std::move(app), std::move(core), listener->Get(), ::getuid());
  }
  app.mine.Reset();
  core.mine.Reset();

  // A window is drawn into two buffers sent as descriptors, and a frame.
  SendTo(app.peer.Get(), app::Hello{1, 1});
  SendTo(app.peer.Get(), app::Join{3});
  SendTo(app.peer.Get(), app::CreateWindow{1, "t", 100, 80});
  SendTo(app.peer.Get(), app::Commit{});
  const int to_core = core.peer.Get();
  Expect(Await<worker::Buffer>(to_core));
  Expect(Await<worker::Buffer>(to_core));
  Expect(Await<worker::Frame>(to_core));

  // A variant redraws the window in full.
  SendTo(to_core, worker::Variant{worker::ThemeVariant::kDark});
  Expect(Await<worker::Frame>(to_core));

  // The core is lost and a new one connects: its theme is at another scale,
  // so the worker makes new buffers, with faces sized after the sandbox.
  core.peer.Reset();
  const UniqueFd client =
      ConnectWithLimit(tree.Root() + '/' + std::to_string(::getpid()));
  Expect(client.Valid());
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  ::fcntl(client.Get(), F_SETFL, O_NONBLOCK);
  Expect(Await<worker::Hello>(client.Get()));
  SendHandshake(client.Get(), false, 512);
  Expect(Await<worker::Buffer>(client.Get()));
  Expect(Await<worker::Frame>(client.Get()));

  // The app goes, and the core closes the last window: the worker ends.
  app.peer.Reset();
  Expect(Await<worker::AppGone>(client.Get()));
  SendTo(client.Get(), worker::Close{1});
  Expect(Await<worker::WindowGone>(client.Get()));
  Expect(Wait(child) == 0);
}

// What a child does under the allow-list: the call with its arguments, whose
// result it ends with.
enum class Call { kSeals, kSetOwner, kSetSignal, kSetFlags };

int Run(Call call) {
  const ::pid_t child = ::fork();
  Expect(child >= 0);
  if (child == 0) {
    const int fd = ::memfd_create("probe", MFD_ALLOW_SEALING);
    if (fd < 0) {
      ::_exit(20);
    }
    DropPrivileges();
    if (!EnterSandbox()) {
      ::_exit(13);
    }
    switch (call) {
      case Call::kSeals:
        ::_exit(::syscall(SYS_fcntl, fd, F_GET_SEALS) >= 0 ? 0 : 21);
      case Call::kSetOwner:
        ::syscall(SYS_fcntl, fd, F_SETOWN, 1);
        break;
      case Call::kSetSignal:
        ::syscall(SYS_fcntl, fd, F_SETSIG, 1);
        break;
      case Call::kSetFlags:
        ::syscall(SYS_fcntl, fd, F_SETFL, 0);
        break;
    }
    ::_exit(22);
  }
  return Wait(child);
}

void TestFcntlRunsOnlyToReadAndAddSeals() {
  Expect(Run(Call::kSeals) == 0);
  Expect(Run(Call::kSetOwner) == -SIGSYS);
  Expect(Run(Call::kSetSignal) == -SIGSYS);
  Expect(Run(Call::kSetFlags) == -SIGSYS);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main(int argc, char **argv) {
  TestFcntlRunsOnlyToReadAndAddSeals();
  RunTreeCases(argc, argv, {TestASandboxedWorkerDrawsRedrawsRescalesAndEnds});
  return check_status();
}
