// Covers: toolkit-parts R58
//
// A rope's allocator over the memory port: a rope built through it gets its
// nodes and bytes from the port, a failing port is a rope that is not built,
// and every block comes back.
#include "core/rope_memory.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "scene/text_rope.h"

// The sizes are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access,google-runtime-int)
namespace {

using solibre::display::scene::TextRope;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::detail::RopeMemory;

std::string TextOf(const TextRope &rope) {
  std::string text;
  rope.ForEachChunk(0, rope.Size(),
                    [&text](std::string_view chunk) { text.append(chunk); });
  return text;
}

void TestARopeTakesItsMemoryFromThePortAndGivesItBack() {
  FailingMemory memory;
  RopeMemory rope_memory(memory);
  {
    const auto rope = TextRope::FromBytes("some text", rope_memory);
    Expect(rope.has_value() && TextOf(*rope) == "some text");
    Expect(memory.live() > 0);
  }
  Expect(memory.live() == 0);
}

void TestARopeIsNotBuiltWhenThePortGivesNothing() {
  FailingMemory memory(0);
  RopeMemory rope_memory(memory);
  Expect(!TextRope::FromBytes("some text", rope_memory).has_value());
  Expect(memory.live() == 0);
}

void TestEveryAllocationFailingInTurnLeavesTheTextAsItWas() {
  FailingMemory memory;
  RopeMemory rope_memory(memory);
  auto rope = TextRope::FromBytes("hello", rope_memory);
  Expect(rope.has_value());
  const std::string text(300, 'x');
  const long held = memory.live();
  for (long at = 0; at < 4; ++at) {
    memory.FailFrom(at);
    const auto replaced = rope->Replace(2, 3, text, rope_memory);
    if (!replaced.has_value()) {
      Expect(TextOf(*rope) == "hello" && memory.live() == held);
    }
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access,google-runtime-int)

int main() {
  TestARopeTakesItsMemoryFromThePortAndGivesItBack();
  TestARopeIsNotBuiltWhenThePortGivesNothing();
  TestEveryAllocationFailingInTurnLeavesTheTextAsItWas();
  return check_status();
}
