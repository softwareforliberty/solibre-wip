// Covers: toolkit-demo R55
//
// The one queue another thread may add to: what is posted comes out in order
// on the draining thread, and each post wakes the loop.
#include "core/post_queue.h"

#include <cstddef>
#include <thread>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"

// The numbers are counts of posts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::PostQueue;
using solibre::toolkit::testing::FakePlatform;

void TestNothingPostedDrainsNothing() {
  FakePlatform platform;
  PostQueue queue(platform.Wakeup());

  Expect(queue.Drain().empty());
  Expect(platform.Wakes() == 0);
}

void TestPostsComeOutInOrderAndOnlyOnce() {
  FakePlatform platform;
  PostQueue queue(platform.Wakeup());
  std::vector<int> order;
  queue.Post([&] { order.push_back(1); });
  queue.Post([&] { order.push_back(2); });

  for (const auto &function : queue.Drain()) {
    function();
  }
  Expect((order == std::vector<int>{1, 2}));
  Expect(queue.Drain().empty());
}

void TestEachPostWakesTheLoop() {
  FakePlatform platform;
  PostQueue queue(platform.Wakeup());
  queue.Post([] {});
  queue.Post([] {});

  Expect(platform.Wakes() == 2);
}

void TestPostsFromAnotherThreadAreDrainedInTheirOrder() {
  FakePlatform platform;
  PostQueue queue(platform.Wakeup());
  std::vector<int> order;
  const std::thread::id loop = std::this_thread::get_id();
  bool all_on_the_loop = true;
  std::thread poster([&] {
    for (int index = 0; index < 100; ++index) {
      queue.Post([&, index] {
        order.push_back(index);
        all_on_the_loop = all_on_the_loop && std::this_thread::get_id() == loop;
      });
    }
  });
  poster.join();

  for (const auto &function : queue.Drain()) {
    function();
  }
  Expect(order.size() == 100);
  for (int index = 0; index < 100; ++index) {
    Expect(order.at(static_cast<std::size_t>(index)) == index);
  }
  Expect(all_on_the_loop);
  Expect(platform.Wakes() == 100);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNothingPostedDrainsNothing();
  TestPostsComeOutInOrderAndOnlyOnce();
  TestEachPostWakesTheLoop();
  TestPostsFromAnotherThreadAreDrainedInTheirOrder();
  return check_status();
}
