// Covers: text-editor R12
//
// `AreaText`, a text area's text read through the public API: its size, its
// chunks, which live as long as any handle to the text, a range copied out
// and equality.
#include "solibre/toolkit/area_text.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "api/area_text_access.h"
#include "core/area_text_body.h"
#include "scene/text_rope.h"
#include "solibre/toolkit/error.h"

// The sizes and bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::AreaText;
using solibre::toolkit::Error;
using solibre::toolkit::detail::AreaTextAccess;
using solibre::toolkit::detail::AreaTextBody;

AreaText TextOf(std::string_view text) {
  auto rope = scene::TextRope::FromBytes(text);
  Expect(rope.has_value());
  return AreaTextAccess::Make(std::make_shared<const AreaTextBody>(*rope));
}

std::string Joined(const AreaText &text) {
  std::string joined;
  text.ForEachChunk([&joined](std::string_view chunk) { joined += chunk; });
  return joined;
}

void TestATextWithNoBodyIsEmpty() {
  const AreaText empty;

  Expect(empty.Size() == 0);
  Expect(Joined(empty).empty());
  Expect(empty == AreaText());
  const auto copy = empty.Copy(0, 0);
  Expect(copy.has_value() && copy->empty());
  Expect(empty.Copy(0, 1).error() == Error::kOutOfRange);
}

void TestATextHasASizeAndChunksInOrder() {
  const std::string bytes(150000, 'x');
  const AreaText text = TextOf(bytes);

  Expect(text.Size() == bytes.size());
  Expect(Joined(text) == bytes);
}

void TestARangeIsCopiedOrRefused() {
  const AreaText text = TextOf("one\ntwo");

  Expect(text.Copy(4, 7).value() == "two");
  Expect(text.Copy(0, 8).error() == Error::kOutOfRange);
  Expect(text.Copy(5, 4).error() == Error::kOutOfRange);
}

void TestTheChunksLiveAsLongAsAnyHandle() {
  std::string seen;
  {
    auto original = std::make_unique<AreaText>(TextOf("kept alive"));
    const AreaText copy = *original;
    original.reset();
    seen = Joined(copy);
  }

  Expect(seen == "kept alive");
}

void TestTextsAreEqualWhenTheirBytesAre() {
  const AreaText one = TextOf("same");
  const AreaText same = TextOf("same");
  AreaText moved = TextOf("other");
  moved = one;

  Expect(one == same);
  Expect(!(one == TextOf("sama")));
  Expect(!(one == AreaText()));
  Expect(moved == one);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATextWithNoBodyIsEmpty();
  TestATextHasASizeAndChunksInOrder();
  TestARangeIsCopiedOrRefused();
  TestTheChunksLiveAsLongAsAnyHandle();
  TestTextsAreEqualWhenTheirBytesAre();
  return check_status();
}
