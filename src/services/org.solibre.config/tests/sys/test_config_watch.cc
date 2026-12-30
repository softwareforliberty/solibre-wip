// Covers: config R20, R9
//
// The loop watch helper over a fake event loop that records the handlers it is
// given and refuses on demand: each handler calls its config's dispatch, an
// In-memory Config's -1 makes no watch and no line, a refused watch says its
// line and the rest are watched, and destroying the helper ends every watch.
#include "config_watch.h"

#include <cstddef>
#include <cstdio>
#include <expected>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers below are descriptors of a fake loop.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::ConfigWatches;
using solibre::config::WatchedConfig;
using solibre::testing::Expect;

// The loop's reason for a refusal.
struct Refusal {};

// A loop that keeps what it was asked to watch.
class FakeLoop {
 public:
  // The handle of one watch, which the loop forgets when it is destroyed.
  class Handle {
   public:
    Handle(FakeLoop *loop, int descriptor) : loop_(loop), fd_(descriptor) {}
    ~Handle() {
      if (loop_ != nullptr) {
        loop_->handlers_.erase(fd_);
        ++loop_->ended_;
      }
    }
    Handle(Handle &&other) noexcept
        : loop_(std::exchange(other.loop_, nullptr)), fd_(other.fd_) {}
    Handle &operator=(Handle &&) = delete;
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;

   private:
    FakeLoop *loop_;
    int fd_;
  };

  std::expected<Handle, Refusal> Watch(int descriptor,
                                       std::function<void()> on_readable) {
    asked_.push_back(descriptor);
    if (refused_.contains(descriptor)) {
      return std::unexpected(Refusal{});
    }
    handlers_[descriptor] = std::move(on_readable);
    return Handle(this, descriptor);
  }

  void Refuse(int descriptor) { refused_.insert(descriptor); }
  // Makes the descriptor readable for one turn.
  // False when nothing watches the descriptor.
  bool Readable(int descriptor) {
    const auto watched = handlers_.find(descriptor);
    if (watched == handlers_.end()) {
      return false;
    }
    watched->second();
    return true;
  }
  [[nodiscard]] const std::vector<int> &Asked() const { return asked_; }
  [[nodiscard]] std::size_t Watching() const { return handlers_.size(); }
  [[nodiscard]] int Ended() const { return ended_; }

 private:
  std::map<int, std::function<void()>> handlers_;
  std::set<int> refused_;
  std::vector<int> asked_;
  int ended_ = 0;
};

void TestEachHandlerCallsItsConfigsDispatch() {
  FakeLoop loop;
  int sidebar = 0;
  int windows = 0;
  const std::vector<WatchedConfig> configs{
      {.name = "sidebar",
       .descriptor = 5,
       .dispatch = [&sidebar] { ++sidebar; }},
      {.name = "windows", .descriptor = 6, .dispatch = [&windows] {
         ++windows;
       }}};
  const ConfigWatches<FakeLoop> watches(loop, "files", configs,
                                        [](const std::string &) {});

  Expect(loop.Readable(6));
  Expect(loop.Readable(6));
  Expect(loop.Readable(5));

  Expect(sidebar == 1);
  Expect(windows == 2);
}

// An In-memory Config's -1 makes no watch and no line.
void TestADescriptorOfMinusOneMakesNoWatchAndNoLine() {
  FakeLoop loop;
  std::vector<std::string> said;
  const std::vector<WatchedConfig> configs{
      {.name = "sidebar", .descriptor = -1, .dispatch = [] {}},
      {.name = "windows", .descriptor = 6, .dispatch = [] {}}};

  const ConfigWatches<FakeLoop> watches(
      loop, "files", configs,
      [&said](const std::string &line) { said.push_back(line); });

  Expect(loop.Asked() == std::vector<int>{6});
  Expect(said.empty());
}

// A refused watch says its line, and the rest are watched.
void TestARefusedWatchSaysItsLineAndTheRestAreWatched() {
  FakeLoop loop;
  loop.Refuse(5);
  std::vector<std::string> said;
  int windows = 0;
  const std::vector<WatchedConfig> configs{
      {.name = "sidebar", .descriptor = 5, .dispatch = [] {}},
      {.name = "windows", .descriptor = 6, .dispatch = [&windows] {
         ++windows;
       }}};

  const ConfigWatches<FakeLoop> watches(
      loop, "files", configs,
      [&said](const std::string &line) { said.push_back(line); });

  Expect(said ==
         std::vector<std::string>{"files: cannot watch the sidebar config"});
  Expect(loop.Watching() == 1);
  Expect(loop.Readable(6));
  Expect(windows == 1);
}

// Destroying the helper ends every watch it made.
void TestDestroyingTheHelperEndsEveryWatch() {
  FakeLoop loop;
  const std::vector<WatchedConfig> configs{
      {.name = "sidebar", .descriptor = 5, .dispatch = [] {}},
      {.name = "windows", .descriptor = 6, .dispatch = [] {}}};
  {
    const ConfigWatches<FakeLoop> watches(loop, "files", configs,
                                          [](const std::string &) {});
    Expect(loop.Watching() == 2);
    Expect(loop.Ended() == 0);
  }

  Expect(loop.Watching() == 0);
  Expect(loop.Ended() == 2);
}

// The helper is move-only, so a watch has one owner.
static_assert(!std::is_copy_constructible_v<ConfigWatches<FakeLoop>>);
static_assert(std::is_move_constructible_v<ConfigWatches<FakeLoop>>);

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  // A failed check is seen even when a test then ends the program.
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  TestEachHandlerCallsItsConfigsDispatch();
  TestADescriptorOfMinusOneMakesNoWatchAndNoLine();
  TestARefusedWatchSaysItsLineAndTheRestAreWatched();
  TestDestroyingTheHelperEndsEveryWatch();
  return check_status();
}
