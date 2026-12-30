// Covers: display-core R20, R29; config-service R52, R53
//
// The event loop: descriptors, SIGTERM through a signalfd and a
// timer, with every start failure reported.
#include "kit/event_loop.h"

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

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/child_process.h"
#include "../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../tests/support/cxx/open_path.h"
#include "kit/clock.h"
#include "kit/unique_fd.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::kit::BlockTermination;
using solibre::kit::EventLoop;
using solibre::kit::NowMs;
using solibre::kit::UniqueFd;
using solibre::testing::FailedWith;
using solibre::testing::OpenPath;

struct Pipe {
  UniqueFd read_end;
  UniqueFd write_end;
};

Pipe MakePipe() {
  std::array<int, 2> ends{};
  CHECK(::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) == 0);
  return {.read_end = UniqueFd(ends[0]), .write_end = UniqueFd(ends[1])};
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
  return solibre::testing::RunInChild([checks] {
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

// Unwatches a descriptor that is not watched, and the invalid one.
void UnwatchWhatIsNotWatched(EventLoop &loop, const Pipe &pipe) {
  loop.Unwatch(pipe.read_end.Get());
  loop.Unwatch(-1);
}

void TestUnwatchingADescriptorNotWatchedChangesNothing() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  UnwatchWhatIsNotWatched(*loop, pipe);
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
  const auto serve = [&](const Pipe &mine, const Pipe &other) {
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

void TestAHangUpIsGivenToTheHandler() {
  const auto loop = MakeLoop();
  Pipe pipe = MakePipe();
  std::uint32_t seen = 0;
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t events) {
                      seen = events;
                      loop->Stop(0);
                    })
            .has_value());
  pipe.write_end.Reset();
  CHECK(loop->Run() == 0);
  CHECK((seen & EPOLLHUP) != 0);
}

void TestUnwatchStopsTheHandlerBeingCalled() {
  const auto loop = MakeLoop();
  const Pipe watched = MakePipe();
  const Pipe other = MakePipe();
  int calls = 0;
  CHECK(loop->Watch(watched.read_end.Get(), [&](std::uint32_t) { ++calls; })
            .has_value());
  CHECK(loop->Watch(other.read_end.Get(),
                    [&](std::uint32_t) {
                      Drain(other);
                      loop->Stop(0);
                    })
            .has_value());
  loop->Unwatch(watched.read_end.Get());
  Poke(watched);
  Poke(other);
  CHECK(loop->Run() == 0);
  CHECK(calls == 0);
}

void TestAHandlerMayUnwatchItself() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  int calls = 0;
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t) {
                      ++calls;
                      loop->Unwatch(pipe.read_end.Get());
                      // The handler's own captures stay valid after it.
                      loop->Stop(calls);
                    })
            .has_value());
  Poke(pipe);
  CHECK(loop->Run() == 1);
  CHECK(calls == 1);
}

void TestUnwatchingADescriptorWaitingInTheSameBatchSkipsItsHandler() {
  const auto loop = MakeLoop();
  const Pipe first = MakePipe();
  const Pipe second = MakePipe();
  int calls = 0;
  // Whichever handler runs first unwatches the other, whose event is ready in
  // the same batch, so that one finds no handler.
  CHECK(loop->Watch(first.read_end.Get(),
                    [&](std::uint32_t) {
                      ++calls;
                      Drain(first);
                      loop->Unwatch(second.read_end.Get());
                    })
            .has_value());
  CHECK(loop->Watch(second.read_end.Get(),
                    [&](std::uint32_t) {
                      ++calls;
                      Drain(second);
                      loop->Unwatch(first.read_end.Get());
                    })
            .has_value());
  loop->OnTimer([&] { loop->Stop(0); });
  Poke(first);
  Poke(second);
  loop->ArmTimer(NowMs() + 30);
  CHECK(loop->Run() == 0);
  CHECK(calls == 1);
}

void TestUnwatchOfADescriptorNotWatchedChangesNothing() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  UnwatchWhatIsNotWatched(*loop, pipe);
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t) {
                      Drain(pipe);
                      loop->Stop(6);
                    })
            .has_value());
  Poke(pipe);
  CHECK(loop->Run() == 6);
}

void TestAnUnwatchedDescriptorCanBeWatchedAgain() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  CHECK(loop->Watch(pipe.read_end.Get(), [](std::uint32_t) {}).has_value());
  loop->Unwatch(pipe.read_end.Get());
  int calls = 0;
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t) {
                      ++calls;
                      Drain(pipe);
                      loop->Stop(0);
                    })
            .has_value());
  Poke(pipe);
  CHECK(loop->Run() == 0);
  CHECK(calls == 1);
}

// A pipe's write end is writable until the pipe is full, which makes it a
// descriptor that is ready for EPOLLOUT at once.
void TestSetWritableMakesAWritableDescriptorReady() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  std::uint32_t seen = 0;
  CHECK(loop->Watch(pipe.write_end.Get(),
                    [&](std::uint32_t events) {
                      seen = events;
                      loop->Stop(0);
                    })
            .has_value());
  loop->SetWritable(pipe.write_end.Get(), true);
  CHECK(loop->Run() == 0);
  CHECK((seen & EPOLLOUT) != 0);
}

void TestWatchAloneWaitsForReadingNotWriting() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  bool called = false;
  CHECK(loop->Watch(pipe.write_end.Get(), [&](std::uint32_t) { called = true; })
            .has_value());
  loop->OnTimer([&] { loop->Stop(0); });
  loop->ArmTimer(NowMs() + 30);
  CHECK(loop->Run() == 0);
  CHECK(!called);
}

void TestSetWritableFalseDropsWritingAndKeepsReading() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  int writable_calls = 0;
  int readable_calls = 0;
  CHECK(loop->Watch(pipe.read_end.Get(),
                    [&](std::uint32_t events) {
                      writable_calls += (events & EPOLLOUT) != 0 ? 1 : 0;
                      readable_calls += (events & EPOLLIN) != 0 ? 1 : 0;
                      Drain(pipe);
                      loop->Stop(0);
                    })
            .has_value());
  loop->SetWritable(pipe.read_end.Get(), true);
  loop->SetWritable(pipe.read_end.Get(), false);
  Poke(pipe);
  CHECK(loop->Run() == 0);
  CHECK(writable_calls == 0);
  CHECK(readable_calls == 1);
}

void TestSetWritableOnADescriptorNotWatchedChangesNothing() {
  const auto loop = MakeLoop();
  const Pipe pipe = MakePipe();
  loop->SetWritable(pipe.write_end.Get(), true);
  loop->SetWritable(-1, false);
  loop->OnTimer([&] { loop->Stop(2); });
  loop->ArmTimer(NowMs() + 10);
  CHECK(loop->Run() == 2);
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
  TestAHangUpIsGivenToTheHandler();
  TestUnwatchStopsTheHandlerBeingCalled();
  TestAHandlerMayUnwatchItself();
  TestUnwatchingADescriptorWaitingInTheSameBatchSkipsItsHandler();
  TestUnwatchOfADescriptorNotWatchedChangesNothing();
  TestAnUnwatchedDescriptorCanBeWatchedAgain();
  TestSetWritableMakesAWritableDescriptorReady();
  TestWatchAloneWaitsForReadingNotWriting();
  TestSetWritableFalseDropsWritingAndKeepsReading();
  TestSetWritableOnADescriptorNotWatchedChangesNothing();
  return check_status();
}
