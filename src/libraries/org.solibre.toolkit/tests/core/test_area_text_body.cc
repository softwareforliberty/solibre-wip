// Covers: text-editor R12
//
// What an `AreaText` shares: a rope behind a handle that reads it, its chunks
// in order, a range copied out, and the ranges and sizes it refuses.
#include "core/area_text_body.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/text_rope.h"
#include "solibre/toolkit/error.h"

// The sizes and bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::AreaTextBody;

AreaTextBody BodyOf(std::string_view text) {
  auto rope = scene::TextRope::FromBytes(text);
  Expect(rope.has_value());
  return AreaTextBody(*rope);
}

void TestABodyHasTheSizeOfItsRope() {
  Expect(BodyOf("").Size() == 0);
  Expect(BodyOf("héllo").Size() == 6);
}

void TestEachChunkIsVisitedInOrder() {
  const std::string text(200000, 'a');
  const AreaTextBody body = BodyOf(text);

  std::string joined;
  std::size_t chunks = 0;
  body.ForEachChunk([&](std::string_view chunk) {
    joined += chunk;
    ++chunks;
  });

  Expect(joined == text);
  Expect(chunks > 1);
}

void TestARangeIsCopiedOut() {
  const AreaTextBody body = BodyOf("one\ntwo\nthree");

  const auto middle = body.Copy(4, 7);
  Expect(middle.has_value() && *middle == "two");
  const auto all = body.Copy(0, 13);
  Expect(all.has_value() && *all == "one\ntwo\nthree");
  const auto none = body.Copy(5, 5);
  Expect(none.has_value() && none->empty());
}

void TestARangePastTheEndOrBackwardsIsOutOfRange() {
  const AreaTextBody body = BodyOf("one\ntwo");

  Expect(body.Copy(0, 8).error() == Error::kOutOfRange);
  Expect(body.Copy(8, 9).error() == Error::kOutOfRange);
  Expect(body.Copy(4, 3).error() == Error::kOutOfRange);
}

void TestARangeOverTheLimitIsNoMemory() {
  const AreaTextBody body = BodyOf("one\ntwo");

  Expect(body.Copy(0, 7, 6).error() == Error::kNoMemory);
  Expect(body.Copy(0, 7, 7).has_value());
  // The limit is on the range's length, not on where it is.
  Expect(body.Copy(4, 7, 3).has_value());
  Expect(body.Copy(4, 7, 2).error() == Error::kNoMemory);
}

void TestACopyReservesOnlyItsRange() {
  const AreaTextBody body = BodyOf(std::string(2000, 'x'));

  const auto copy = body.Copy(1900, 1910);

  Expect(copy.has_value() && copy->size() == 10);
  Expect(copy->capacity() < 1000);
}

void TestTwoBodiesAreEqualWhenTheirBytesAre() {
  const AreaTextBody one = BodyOf("same");
  const AreaTextBody two = BodyOf("same");

  Expect(one.Equals(two));
  Expect(!one.Equals(BodyOf("sama")));
  Expect(!one.Equals(BodyOf("sam")));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestABodyHasTheSizeOfItsRope();
  TestEachChunkIsVisitedInOrder();
  TestARangeIsCopiedOut();
  TestARangePastTheEndOrBackwardsIsOutOfRange();
  TestARangeOverTheLimitIsNoMemory();
  TestACopyReservesOnlyItsRange();
  TestTwoBodiesAreEqualWhenTheirBytesAre();
  return check_status();
}
