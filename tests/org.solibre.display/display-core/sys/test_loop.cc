// Covers: display-core R20, R29
//
// The core's event loop: descriptors, SIGTERM through a signalfd and a
// timer, with every start failure reported.
#include "sys/loop.h"

#include <fcntl.h>
// kill, sigemptyset, sigaddset, sigprocmask and sigismember are POSIX.
#include <signal.h>     // NOLINT(modernize-deprecated-headers)
#include <sys/epoll.h>  // NOLINT(misc-include-cleaner)
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <memory>
#include <utility>

#include "../../../support/check.h"
#include "../../child_process.h"
#include "failed_with.h"
#include "open_path.h"
#include "shared/unique_fd.h"
#include "sys/clock.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BlockTermination;
using solibre::display::EventLoop;
using solibre::display::FailedWith;
using solibre::display::NowMs;
using solibre::display::OpenPath;
using solibre::display::UniqueFd;

struct Pipe {
  UniqueFd read_end;
  UniqueFd write_end;
};

Pipe MakePipe() {
  std::array<int, 2> ends{};
  CHECK(::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) == 0);
  return {UniqueFd(ends[0]), UniqueFd(ends[1])};
}

void Poke(const Pipe &pipe) {
  CHECK(::write(pipe.write_end.Get(), "x", 1) == 1);
}

void Drain(const Pipe &pipe) {
  char byte = 0;
  CHECK(::read(pipe.read_end.Get(), &byte, 1) == 1);
}

std::unique_ptr<EventLoop> MakeLoop() {
  auto loop = EventLoop::Create();
  CHECK(loop.has_value());
  return loop.has_value() ? std::move(*loop) : nullptr;
}

void TestAReadyDescriptorCallsItsHandlerWithTheEvents() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  std::uint32_t seen = 0;
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t events) {
                      seen = events;
                      Drain(pipe);
                      loop->Stop(7);
                    })
            .has_value());
  Poke(pipe);
  CHECK(loop->Run() == 7);
  CHECK((seen & EPOLLIN) != 0);
}

void TestSigtermEndsRunWithStatusZeroAndKillsNothing() {
  const auto loop = MakeLoop();
  CHECK(::kill(::getpid(), SIGTERM) == 0);
  CHECK(loop->Run() == 0);
}

void TestSigtermSentBeforeTheLoopWasMadeStillEndsRun() {
  sigset_t set;
  sigemptyset(&set);
  sigaddset(&set, SIGTERM);
  CHECK(::sigprocmask(SIG_BLOCK, &set, nullptr) == 0);
  CHECK(::kill(::getpid(), SIGTERM) == 0);
  const auto loop = MakeLoop();
  CHECK(loop->Run() == 0);
}

bool TermIsBlocked() {
  sigset_t blocked;
  return ::sigprocmask(SIG_BLOCK, nullptr, &blocked) == 0 &&
         ::sigismember(&blocked, SIGTERM) == 1;
}

// Runs the checks in a child that starts with SIGTERM unblocked, whatever the
// tests before this one left in the mask, and gives its exit status: 0 when
// SIGTERM is blocked afterwards by what the call did.
int InChildWithSigtermUnblocked(bool (*checks)()) {
  return solibre::display::RunInChild([checks] {
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGTERM);
    const bool ready =
        ::sigprocmask(SIG_UNBLOCK, &set, nullptr) == 0 && !TermIsBlocked();
    return ready && checks() ? 0 : 1;
  });
}

void TestBlockTerminationBlocksSigtermWithNoLoop() {
  CHECK(InChildWithSigtermUnblocked([] {
          return BlockTermination().has_value() && TermIsBlocked();
        }) == 0);
}

void TestCreateBlocksSigterm() {
  CHECK(InChildWithSigtermUnblocked([] {
          const auto loop = EventLoop::Create();
          return loop.has_value() && TermIsBlocked();
        }) == 0);
}

void TestTheTimerFiresOnceAtItsTime() {
  const auto loop = MakeLoop();
  int fired = 0;
  const double armed_at = NowMs();
  double fired_at = 0;
  loop->OnTimer([&] {
    ++fired;
    fired_at = NowMs();
    loop->Stop(3);
  });
  loop->ArmTimer(armed_at + 30);
  CHECK(loop->Run() == 3);
  CHECK(fired == 1);
  CHECK(fired_at - armed_at >= 29);
}

void TestATimerInThePastFiresAtOnce() {
  const auto loop = MakeLoop();
  bool fired = false;
  loop->OnTimer([&] {
    fired = true;
    loop->Stop(0);
  });
  loop->ArmTimer(NowMs() - 1000);
  CHECK(loop->Run() == 0);
  CHECK(fired);
}

void TestADisarmedTimerDoesNotFire() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  bool fired = false;
  loop->OnTimer([&] { fired = true; });
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t) {
                      Drain(pipe);
                      loop->Stop(0);
                    })
            .has_value());
  loop->ArmTimer(NowMs() + 20);
  loop->DisarmTimer();
  // Longer than the timer's time, so that it would have fired by now.
  ::usleep(60000);
  Poke(pipe);
  CHECK(loop->Run() == 0);
  CHECK(!fired);
}

void TestArmingAgainMovesTheTimer() {
  const auto loop = MakeLoop();
  int fired = 0;
  loop->OnTimer([&] {
    ++fired;
    loop->Stop(0);
  });
  loop->ArmTimer(NowMs() + 100000);
  loop->ArmTimer(NowMs() + 10);
  CHECK(loop->Run() == 0);
  CHECK(fired == 1);
}

void TestATimerWithNoHandlerIsReadAndIgnored() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t) {
                      Drain(pipe);
                      loop->Stop(5);
                    })
            .has_value());
  loop->ArmTimer(NowMs() - 1);
  ::usleep(20000);
  Poke(pipe);
  CHECK(loop->Run() == 5);
}

void TestWatchReportsADescriptorEpollRefuses() {
  const auto loop = MakeLoop();
  const auto result = loop->Watch(-1, [](std::uint32_t) {});
  CHECK(FailedWith(result, EBADF));
}

void TestWatchReportsAFileEpollCannotWatch() {
  const auto loop = MakeLoop();
  const UniqueFd file(OpenPath("/dev/null", O_RDONLY));
  const auto result = loop->Watch(file.Get(), [](std::uint32_t) {});
  CHECK(FailedWith(result, EPERM));
}

void TestWatchingADescriptorTwiceIsAnErrorThatKeepsTheFirstHandler() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  int first = 0;
  int second = 0;
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t) {
                      ++first;
                      Drain(pipe);
                      loop->Stop(0);
                    })
            .has_value());
  const auto again =
      loop->Watch(pipe.read_end.Get(), [&](std::uint32_t) { ++second; });
  CHECK(FailedWith(again, EEXIST));
  Poke(pipe);
  CHECK(loop->Run() == 0);
  CHECK(first == 1);
  CHECK(second == 0);
}

void TestAnUnwatchedDescriptorIsNotServedAndMayBeWatchedAgain() {
  const auto loop = MakeLoop();
  const Pipe gone = MakePipe();
  const Pipe live = MakePipe();
  int served = 0;
  CHECK(loop->Watch(gone.read_end.Get(), [&](std::uint32_t) { ++served; })
            .has_value());
  loop->Unwatch(gone.read_end.Get());
  CHECK(loop->Watch(live.read_end.Get(),
                    [&](std::uint32_t) {
                      Drain(live);
                      loop->Stop(3);
                    })
            .has_value());
  Poke(gone);
  Poke(live);
  CHECK(loop->Run() == 3);
  CHECK(served == 0);
  CHECK(loop->Watch(gone.read_end.Get(), [&](std::uint32_t) { ++served; })
            .has_value());
}

void TestUnwatchingADescriptorNotWatchedChangesNothing() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  loop->Unwatch(pipe.read_end.Get());
  loop->Unwatch(-1);
  CHECK(loop->Watch(pipe.read_end.Get(), [](std::uint32_t) {}).has_value());
}

void TestAHandlerMayUnwatchItsOwnDescriptor() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  int calls = 0;
  int seen = 0;
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&, fd = pipe.read_end.Get()](std::uint32_t events) {
                      loop->Unwatch(fd);
                      Drain(pipe);
                      ++calls;
                      seen = static_cast<int>(events);
                      loop->Stop(4);
                    })
            .has_value());
  Poke(pipe);
  CHECK(loop->Run() == 4);
  CHECK(calls == 1);
  CHECK(seen != 0);
}

void TestAHandlerMayUnwatchADescriptorReadyInTheSameBatch() {
  const auto loop = MakeLoop();
  const Pipe a = MakePipe();
  const Pipe b = MakePipe();
  int served = 0;
  // Whichever of the two is served first unwatches the other.
  auto serve = [&](const Pipe &mine, const Pipe &other) {
    return [&](std::uint32_t) {
      ++served;
      loop->Unwatch(other.read_end.Get());
      Drain(mine);
      loop->Stop(5);
    };
  };
  CHECK(loop->Watch(a.read_end.Get(), serve(a, b)).has_value());
  CHECK(loop->Watch(b.read_end.Get(), serve(b, a)).has_value());
  Poke(a);
  Poke(b);
  CHECK(loop->Run() == 5);
  CHECK(served == 1);
}

void TestStopEndsTheBatchAtOnce() {
  const auto loop = MakeLoop();
  const Pipe a = MakePipe();
  const Pipe b = MakePipe();
  int calls = 0;
  CHECK(loop->Watch(a.read_end.Get(),
                    [&](std::uint32_t) {
                      ++calls;
                      loop->Stop(1);
                    })
            .has_value());
  CHECK(loop->Watch(b.read_end.Get(),
                    [&](std::uint32_t) {
                      ++calls;
                      loop->Stop(1);
                    })
            .has_value());
  Poke(a);
  Poke(b);
  CHECK(loop->Run() == 1);
  CHECK(calls == 1);
}

void TestSigtermIsReadSoALaterLoopDoesNotSeeItAgain() {
  const auto first = MakeLoop();
  CHECK(::kill(::getpid(), SIGTERM) == 0);
  CHECK(first->Run() == 0);
  const auto second = MakeLoop();
  const Pipe pipe = MakePipe();
  CHECK(second
            ->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t) {
                      Drain(pipe);
                      second->Stop(4);
                    })
            .has_value());
  Poke(pipe);
  CHECK(second->Run() == 4);
}

void TestARunThatIsAlreadyStoppedReturnsItsStatus() {
  const auto loop = MakeLoop();
  loop->Stop(9);
  CHECK(loop->Run() == 9);
}

void TestASecondLoopGetsItsOwnDescriptors() {
  const auto first = MakeLoop();
  const auto second = MakeLoop();
  CHECK(first != nullptr && second != nullptr);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAReadyDescriptorCallsItsHandlerWithTheEvents();
  TestSigtermEndsRunWithStatusZeroAndKillsNothing();
  TestSigtermSentBeforeTheLoopWasMadeStillEndsRun();
  TestBlockTerminationBlocksSigtermWithNoLoop();
  TestCreateBlocksSigterm();
  TestTheTimerFiresOnceAtItsTime();
  TestATimerInThePastFiresAtOnce();
  TestADisarmedTimerDoesNotFire();
  TestArmingAgainMovesTheTimer();
  TestATimerWithNoHandlerIsReadAndIgnored();
  TestWatchReportsADescriptorEpollRefuses();
  TestWatchReportsAFileEpollCannotWatch();
  TestWatchingADescriptorTwiceIsAnErrorThatKeepsTheFirstHandler();
  TestAnUnwatchedDescriptorIsNotServedAndMayBeWatchedAgain();
  TestUnwatchingADescriptorNotWatchedChangesNothing();
  TestAHandlerMayUnwatchItsOwnDescriptor();
  TestAHandlerMayUnwatchADescriptorReadyInTheSameBatch();
  TestStopEndsTheBatchAtOnce();
  TestSigtermIsReadSoALaterLoopDoesNotSeeItAgain();
  TestARunThatIsAlreadyStoppedReturnsItsStatus();
  TestASecondLoopGetsItsOwnDescriptors();
  return check_status();
}
