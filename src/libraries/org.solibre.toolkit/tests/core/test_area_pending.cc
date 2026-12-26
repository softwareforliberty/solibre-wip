// Covers: file-tracking R40
//
// The text before each unanswered change: a refusal gives back the text the
// worker applied last and forgets what was built on the refused change; an
// answer frees the texts before it; and an offset on a text the worker drew
// is mapped forward through the changes made after it.
#include "core/area_pending.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/text_rope.h"

namespace {

using solibre::display::scene::TextRope;
using solibre::testing::Expect;
using solibre::toolkit::detail::AreaPending;

TextRope Rope(std::string_view text) {
  auto made = TextRope::FromBytes(text);
  Expect(made.has_value());
  return made.value_or(TextRope());
}

void TestARefusalGivesBackTheTextTheChangeWasMadeOn() {
  AreaPending pending;
  pending.Changed(2, 1, Rope("hello"), 0, 1, 1);
  pending.Changed(3, 2, Rope("jello"), 4, 5, 1);
  const auto refusal = pending.Refused(2);
  Expect(refusal.has_value());
  Expect(refusal && refusal->text == Rope("hello") && refusal->serial == 1);
  // The change built on the refused one goes with it.
  Expect(pending.Count() == 0);
}

void TestARefusalOfALaterChangeKeepsTheEarlierOnes() {
  AreaPending pending;
  pending.Changed(2, 1, Rope("a"), 0, 0, 1);
  pending.Changed(3, 2, Rope("ab"), 0, 0, 1);
  const auto refusal = pending.Refused(3);
  Expect(refusal && refusal->text == Rope("ab") && refusal->serial == 2);
  Expect(pending.Count() == 1);
}

void TestARefusalOfAChangeNotKeptGivesNothing() {
  AreaPending pending;
  pending.Changed(2, 1, Rope("a"), 0, 0, 1);
  Expect(!pending.Refused(9).has_value());
  Expect(pending.Count() == 1);
}

void TestAnAnswerFreesTheTextsBeforeIt() {
  AreaPending pending;
  pending.Changed(2, 1, Rope("a"), 0, 0, 1);
  pending.Changed(3, 2, Rope("ab"), 0, 0, 1);
  pending.Changed(4, 3, Rope("abc"), 0, 0, 1);
  pending.Set(3);
  Expect(pending.Count() == 1);
  Expect(!pending.TextAt(1).has_value() && !pending.TextAt(2).has_value());
  const auto kept = pending.TextAt(3);
  Expect(kept && *kept == Rope("abc"));
}

void TestAThousandChangesAreKept() {
  AreaPending pending;
  for (std::uint32_t serial = 2; serial < 1100; ++serial) {
    pending.Changed(serial, serial - 1, Rope("x"), 0, 0, 1);
  }
  Expect(pending.Count() == 1098);
  const auto first = pending.TextAt(1);
  Expect(first.has_value());
}

void TestAnOffsetMapsForwardBeforeInsideAndAfterAChange() {
  AreaPending pending;
  // "0123456789": bytes 3 to 6 replaced by 1 byte, so what is after moves by
  // minus two.
  pending.Changed(2, 1, Rope("0123456789"), 3, 6, 1);
  Expect(pending.MapForward(1, 2) == 2);
  Expect(pending.MapForward(1, 3) == 3);
  Expect(pending.MapForward(1, 4) == 3);
  Expect(pending.MapForward(1, 6) == 4);
  Expect(pending.MapForward(1, 10) == 8);
}

void TestAnOffsetMapsThroughEachLaterChangeInOrder() {
  AreaPending pending;
  pending.Changed(2, 1, Rope("0123456789"), 0, 0, 2);
  pending.Changed(3, 2, Rope("ab0123456789"), 0, 2, 0);
  // Two bytes in front, then the same two taken out again.
  Expect(pending.MapForward(1, 5) == 5);
  Expect(pending.MapForward(1, 1) == 1);
  // The text of serial 2 is mapped through the second change alone.
  Expect(pending.MapForward(2, 5) == 3);
}

}  // namespace

int main() {
  TestARefusalGivesBackTheTextTheChangeWasMadeOn();
  TestARefusalOfALaterChangeKeepsTheEarlierOnes();
  TestARefusalOfAChangeNotKeptGivesNothing();
  TestAnAnswerFreesTheTextsBeforeIt();
  TestAThousandChangesAreKept();
  TestAnOffsetMapsForwardBeforeInsideAndAfterAChange();
  TestAnOffsetMapsThroughEachLaterChangeInOrder();
  return check_status();
}
