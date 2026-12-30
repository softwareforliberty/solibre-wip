// Covers: toolkit-parts R17, R26, R33, R53; desktop R49
//
// A watch on a descriptor, over real pipes and the fake platform, which names
// the watched descriptors that are ready as the system says: the handler runs
// once in each turn the descriptor is readable, and a watch ends where its
// object is destroyed, in its own handler too.
#include <unistd.h>

#include <array>
#include <cstddef>
#include <expected>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "application_cases.h"
#include "harness.h"
#include "in_turns.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/descriptor_watch.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/owned_fd.h"

// The numbers are the interface's limit and arbitrary bytes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {
// jscpd:ignore-start (each case sets up a harness as the others do)

using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::DescriptorWatch;
using solibre::toolkit::Error;
using solibre::toolkit::OwnedFd;
using solibre::toolkit::testing::ExpectAnAboutWithNoHandlerShowsTheAboutWindow;
using solibre::toolkit::testing::
    ExpectAWindowsUndoStackIsItsOwnUntilItIsGivenAnother;
using solibre::toolkit::testing::ExpectOnlyAShownNormalWindowOwnsAPopUpMenu;
using solibre::toolkit::testing::ExpectRemovingOneOfTwoMenusLeavesTheOtherValid;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;

// A pipe: its read end, which the tests watch, and its write end.
class Pipe {
 public:
  Pipe() {
    std::array<int, 2> ends{-1, -1};
    Expect(::pipe(ends.data()) == 0);
    read.Reset(ends.at(0));
    write_.Reset(ends.at(1));
  }
  void Put() const { Expect(::write(write_.Get(), "x", 1) == 1); }
  void Take() const {
    char byte = 0;
    Expect(::read(read.Get(), &byte, 1) == 1);
  }
  // The end the tests watch.
  OwnedFd
      read;  // NOLINT(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

 private:
  OwnedFd write_;
};

void TestAWatchBeforeConnectIsNotConnected() {
  Application application;
  const Pipe pipe;
  Expect(Is(application.Watch(pipe.read, [] {}), Error::kNotConnected));
}

void TestTheHandlerRunsOncePerTurnWhileTheDescriptorIsReadable() {
  Harness harness;
  const Pipe pipe;
  int runs = 0;
  std::optional<DescriptorWatch> watch;
  InTurns(harness, {[&] {
                      auto made =
                          harness.App().Watch(pipe.read, [&] { ++runs; });
                      Expect(made.has_value());
                      watch.emplace(*std::move(made));
                    },
                    [&] { Expect(runs == 0); },
                    [&] {
                      pipe.Put();
                      Expect(runs == 0);
                    },
                    // A turn's posted functions run before its watches.
                    [&] { Expect(runs == 0); }, [&] { Expect(runs == 1); },
                    [&] {
                      Expect(runs == 2);
                      pipe.Take();
                    },
                    [&] { Expect(runs == 3); }});
  Expect(runs == 3);
}

void TestADestroyedWatchIsNoLongerWatchedOrRun() {
  Harness harness;
  const Pipe pipe;
  int runs = 0;
  InTurns(harness, {[&] {
                      const auto watch =
                          harness.App().Watch(pipe.read, [&] { ++runs; });
                      Expect(watch.has_value());
                    },
                    [&] { pipe.Put(); }, [] {}});
  Expect(runs == 0);
  for (const std::vector<int> &list : harness.Platform().watched_lists) {
    Expect(list.empty());
  }
}

void TestAHandlerMayDestroyItsOwnWatch() {
  Harness harness;
  const Pipe pipe;
  int runs = 0;
  std::unique_ptr<DescriptorWatch> watch;
  InTurns(harness, {[&] {
                      auto made = harness.App().Watch(pipe.read, [&] {
                        ++runs;
                        watch.reset();
                      });
                      Expect(made.has_value());
                      watch =
                          std::make_unique<DescriptorWatch>(*std::move(made));
                      pipe.Put();
                    },
                    [] {}, [] {}});
  Expect(runs == 1);
  Expect(watch == nullptr);
}

void TestARefusedWatchWatchesNothing() {
  Harness harness;
  const Pipe pipe;
  std::optional<DescriptorWatch> watch;
  InTurns(
      harness, {[&] {
        const OwnedFd none;
        Expect(Is(harness.App().Watch(none, [] {}), Error::kOutOfRange));
        auto first = harness.App().Watch(pipe.read, [] {});
        Expect(first.has_value());
        watch.emplace(*std::move(first));
        Expect(Is(harness.App().Watch(pipe.read, [] {}), Error::kOutOfRange));
      }});
}

void TestA65thWatchIsRefused() {
  Harness harness;
  std::vector<Pipe> pipes(65);
  std::vector<DescriptorWatch> watches;
  InTurns(harness, {[&] {
            for (std::size_t at = 0; at < 64; ++at) {
              auto made = harness.App().Watch(pipes.at(at).read, [] {});
              Expect(made.has_value());
              watches.push_back(*std::move(made));
            }
            Expect(Is(harness.App().Watch(pipes.at(64).read, [] {}),
                      Error::kLimit));
            watches.pop_back();
            Expect(harness.App().Watch(pipes.at(64).read, [] {}).has_value());
          }});
}

// A watch moved into another takes that one's place: the one it held ends.
void TestAWatchMovedIntoAnotherTakesItsPlaceAndTheOldOneEnds() {
  Harness harness;
  const Pipe first;
  const Pipe second;
  int first_runs = 0;
  int second_runs = 0;
  std::unique_ptr<DescriptorWatch> kept;
  InTurns(harness,
          {[&] {
             auto one = harness.App().Watch(first.read, [&] { ++first_runs; });
             auto two =
                 harness.App().Watch(second.read, [&] { ++second_runs; });
             Expect(one.has_value() && two.has_value());
             kept = std::make_unique<DescriptorWatch>(*std::move(one));
             *kept = *std::move(two);
           },
           [&] {
             first.Put();
             second.Put();
           },
           [] {}, [] {}, [] {}, [] {}});
  Expect(first_runs == 0);
  Expect(second_runs >= 1);
}

// A watch moved into itself stays what it was.
void TestAWatchMovedIntoItselfStaysWatching() {
  Harness harness;
  const Pipe pipe;
  int runs = 0;
  std::unique_ptr<DescriptorWatch> kept;
  InTurns(harness,
          {[&] {
             auto made = harness.App().Watch(pipe.read, [&] { ++runs; });
             Expect(made.has_value());
             kept = std::make_unique<DescriptorWatch>(*std::move(made));
             DescriptorWatch &same = *kept;
             *kept = std::move(same);
           },
           [&] { pipe.Put(); }, [] {}, [] {}, [] {}, [] {}});
  Expect(runs >= 1);
}

void TestAWatchThatOutlivesTheApplicationEndsQuietly() {
  std::optional<DescriptorWatch> watch;
  const Pipe pipe;
  {
    Harness harness;
    InTurns(harness, {[&] {
              auto made = harness.App().Watch(pipe.read, [] {});
              Expect(made.has_value());
              watch.emplace(*std::move(made));
            }});
  }
  watch.reset();
}

void TestAWatchAddsNoTimer() {
  Harness harness;
  const Pipe pipe;
  std::optional<DescriptorWatch> watch;
  InTurns(harness, {[&] {
                      auto made = harness.App().Watch(pipe.read, [] {});
                      Expect(made.has_value());
                      watch.emplace(*std::move(made));
                    },
                    [] {}, [] {}});
  for (const auto &deadline : harness.Platform().deadlines) {
    Expect(!deadline.has_value());
  }
  Expect(!harness.Platform().watched_lists.empty());
  Expect(harness.Platform().watched_lists.back().size() == 1);
  Expect(harness.Platform().watched_lists.back().front() == pipe.read.Get());
}

// A descriptor given as a plain `int`, which something else owns, is watched
// as the `OwnedFd` form is, and stays open when the watch ends (ADR 0028).
void TestABorrowedDescriptorIsWatchedAndStaysOpenAfterTheWatch() {
  Harness harness;
  const Pipe pipe;
  const int borrowed = pipe.read.Get();
  int runs = 0;
  std::optional<DescriptorWatch> watch;
  InTurns(harness, {[&] {
                      auto made =
                          harness.App().Watch(borrowed, [&] { ++runs; });
                      Expect(made.has_value());
                      if (made.has_value()) {
                        watch.emplace(*std::move(made));
                      }
                    },
                    [&] { Expect(runs == 0); },
                    [&] {
                      pipe.Put();
                      Expect(runs == 0);
                    },
                    [&] { Expect(runs == 0); },
                    [&] {
                      Expect(runs == 1);
                      pipe.Take();
                      watch.reset();
                    }});
  Expect(runs == 1);
  // The descriptor is open still: the pipe takes a byte and gives it back.
  pipe.Put();
  pipe.Take();
}

// The `int` form refuses what the `OwnedFd` form does (R17).
void TestABorrowedDescriptorThatIsNotOpenOrIsWatchedAlreadyIsRefused() {
  Harness harness;
  const Pipe pipe;
  std::optional<DescriptorWatch> watch;
  InTurns(
      harness, {[&] {
        Expect(Is(harness.App().Watch(-1, [] {}), Error::kOutOfRange));
        auto first = harness.App().Watch(pipe.read.Get(), [] {});
        Expect(first.has_value());
        if (!first.has_value()) {
          return;
        }
        watch.emplace(*std::move(first));
        Expect(Is(harness.App().Watch(pipe.read.Get(), [] {}),
                  Error::kOutOfRange));
        Expect(Is(harness.App().Watch(pipe.read, [] {}), Error::kOutOfRange));
      }});
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWatchBeforeConnectIsNotConnected();
  TestTheHandlerRunsOncePerTurnWhileTheDescriptorIsReadable();
  TestADestroyedWatchIsNoLongerWatchedOrRun();
  TestAHandlerMayDestroyItsOwnWatch();
  TestARefusedWatchWatchesNothing();
  TestA65thWatchIsRefused();
  TestAWatchMovedIntoAnotherTakesItsPlaceAndTheOldOneEnds();
  TestAWatchMovedIntoItselfStaysWatching();
  TestAWatchThatOutlivesTheApplicationEndsQuietly();
  TestAWatchAddsNoTimer();
  TestABorrowedDescriptorIsWatchedAndStaysOpenAfterTheWatch();
  TestABorrowedDescriptorThatIsNotOpenOrIsWatchedAlreadyIsRefused();
  ExpectAnAboutWithNoHandlerShowsTheAboutWindow();
  ExpectRemovingOneOfTwoMenusLeavesTheOtherValid();
  ExpectOnlyAShownNormalWindowOwnsAPopUpMenu();
  ExpectAWindowsUndoStackIsItsOwnUntilItIsGivenAnother();
  return check_status();
}
