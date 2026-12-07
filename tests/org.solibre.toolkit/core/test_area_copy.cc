// Covers: text-editor R12, R39, Q3
//
// The toolkit's copy of a text area's text: each `area-edited` applied to it,
// inline or from a memfd the worker sealed, mapped and never copied, with the
// last serial applied, and a change it cannot hold leaving the copy as it was.
#include "core/area_copy.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <utility>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../support.h"
#include "protocol/app.h"
#include "scene/text_rope.h"

// The offsets, serials and bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::detail::AreaCopy;
using solibre::toolkit::testing::FakeTextMemory;

// An allocator that gives out the heap's memory until its failing call.
class FailingAllocator final : public scene::RopeAllocator {
 public:
  explicit FailingAllocator(std::size_t fail_at) : fail_at_(fail_at) {}

  void *Allocate(std::size_t bytes) override {
    if (calls_++ == fail_at_) {
      return nullptr;
    }
    return ::operator new(bytes);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    ::operator delete(memory, bytes);
  }

 private:
  std::size_t fail_at_;
  std::size_t calls_ = 0;
};

app::AreaEdited Edit(std::uint32_t serial, std::uint64_t start,
                     std::uint64_t end, std::string text) {
  app::AreaEdited edited;
  edited.window = 1;
  edited.node = 2;
  edited.serial = serial;
  edited.start = start;
  edited.end = end;
  edited.text = std::move(text);
  return edited;
}

std::string TextOf(const AreaCopy &copy) {
  return copy.Body()->Copy(0, copy.Body()->Size()).value();
}

void TestACopyStartsEmptyAtSerialZero() {
  const AreaCopy copy;

  Expect(copy.Body()->Size() == 0);
  Expect(copy.Serial() == 0);
}

void TestAnInlineEditIsAppliedAndItsSerialKept() {
  AreaCopy copy;
  FakeTextMemory memory;

  const auto first = copy.Apply(Edit(1, 0, 0, "hello"), memory);
  Expect(first.has_value());
  Expect(first->start == 0 && first->end == 0);
  Expect(first->inserted->Copy(0, 5).value() == "hello");
  const auto second = copy.Apply(Edit(4, 1, 3, "ipp"), memory);
  Expect(second.has_value());
  Expect(second->start == 1 && second->end == 3);

  Expect(TextOf(copy) == "hipplo");
  Expect(copy.Serial() == 4);
}

void TestAnEditCoveringTheWholeTextReplacesIt() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(1, 0, 0, "old text"), memory).has_value());

  Expect(copy.Apply(Edit(2, 0, 8, "new"), memory).has_value());

  Expect(TextOf(copy) == "new");
}

void TestAnEditFromAMemfdIsMappedNotCopied() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(1, 0, 0, "ab"), memory).has_value());
  const std::string inserted(100000, 'x');
  app::AreaEdited edited = Edit(2, 1, 1, "");
  edited.text_memfd = memory.Provide(inserted);
  const auto mapped = memory.Map(edited.text_memfd);
  Expect(mapped.has_value());

  const auto applied = copy.Apply(edited, memory);

  Expect(applied.has_value());
  Expect(copy.Body()->Size() == 100002);
  Expect(copy.Serial() == 2);
  Expect(applied->inserted->Size() == inserted.size());
  const char *first_byte = nullptr;
  applied->inserted->ForEachChunk([&first_byte](std::string_view chunk) {
    first_byte = first_byte == nullptr ? chunk.data() : first_byte;
  });
  Expect(first_byte == mapped->bytes.data());
}

void TestAMemfdThatCannotBeMappedChangesNothing() {
  AreaCopy copy;
  FakeTextMemory memory;
  Expect(copy.Apply(Edit(1, 0, 0, "kept"), memory).has_value());
  app::AreaEdited edited = Edit(2, 0, 4, "");
  edited.text_memfd = memory.Provide("replacement");
  memory.fail_map = true;

  const auto applied = copy.Apply(edited, memory);

  Expect(!applied.has_value());
  Expect(TextOf(copy) == "kept");
  Expect(copy.Serial() == 1);
}

void TestEveryAllocationThatFailsLeavesTheCopyAsItWas() {
  FakeTextMemory memory;
  std::size_t failures = 0;
  for (std::size_t fail_at = 0; fail_at < 64; ++fail_at) {
    FailingAllocator allocator(fail_at);
    AreaCopy copy(allocator);
    const auto first = copy.Apply(Edit(1, 0, 0, "start"), memory);
    if (!first) {
      Expect(copy.Body()->Size() == 0 && copy.Serial() == 0);
      ++failures;
      continue;
    }
    const auto second = copy.Apply(Edit(2, 1, 4, "ELL"), memory);
    if (!second) {
      Expect(TextOf(copy) == "start" && copy.Serial() == 1);
      ++failures;
      continue;
    }
    Expect(TextOf(copy) == "sELLt" && copy.Serial() == 2);
  }

  Expect(failures > 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestACopyStartsEmptyAtSerialZero();
  TestAnInlineEditIsAppliedAndItsSerialKept();
  TestAnEditCoveringTheWholeTextReplacesIt();
  TestAnEditFromAMemfdIsMappedNotCopied();
  TestAMemfdThatCannotBeMappedChangesNothing();
  TestEveryAllocationThatFailsLeavesTheCopyAsItWas();
  return check_status();
}
