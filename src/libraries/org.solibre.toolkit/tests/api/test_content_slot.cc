// Covers: basic-widgets R11, R16, R19
//
// The one replaceable content of a box, over a fake worker: set, replaced,
// hidden and shown, and content the window refuses.
// jscpd:ignore-start (each test names the headers it uses)
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
// jscpd:ignore-end

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "api/content_slot.h"
#include "api/parts.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"

// The numbers are node ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Column;
using solibre::toolkit::Ignore;
using solibre::toolkit::Label;
using solibre::toolkit::detail::ContentSlot;
using solibre::toolkit::detail::Parts;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::ParentOf;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The parent of the node whose text is `text`, or 0 when no node shows it.
std::uint32_t ParentOfText(Harness &harness, const std::string &text) {
  const auto shown = SentOf<app::SetText>(harness.Platform());
  const auto found = std::ranges::find(shown, text, &app::SetText::text);
  return found == shown.end() ? 0 : ParentOf(harness, found->node);
}

// A window whose content, a column, holds the box of `slot`, node 2.
void Place(Harness &harness, ContentSlot &slot) {
  const Column &column = ContentOf<Column>(harness);
  Expect(Parts::Join(column, slot.Box()).has_value());
}

void TestTheContentSetGoesInTheSlotsBox() {
  Harness harness;
  ContentSlot slot;
  Place(harness, slot);

  const auto set = slot.Set(std::make_unique<Label>("First"));

  Expect(set.has_value());
  Expect(harness.Run() == 1);
  Expect(ParentOfText(harness, "First") == 2);
}

void TestNewContentTakesTheOldContentsPlace() {
  Harness harness;
  ContentSlot slot;
  Place(harness, slot);
  Expect(slot.Set(std::make_unique<Label>("First")).has_value());

  Expect(slot.Set(std::make_unique<Label>("Second")).has_value());

  Expect(harness.Run() == 1);
  Expect(ParentOfText(harness, "First") == 0);
  Expect(ParentOfText(harness, "Second") == 2);
}

void TestContentTheWindowRefusesKeepsTheOld() {
  Harness harness;
  ContentSlot slot;
  Place(harness, slot);
  Expect(slot.Set(std::make_unique<Label>("First")).has_value());
  auto full = std::make_unique<Column>();
  for (int each = 0; each < 5000; ++each) {
    Ignore(full->Add(std::make_unique<Box>()));
  }

  Expect(!slot.Set(std::move(full)).has_value());

  Expect(harness.Run() == 1);
  Expect(ParentOfText(harness, "First") == 2);
}

void TestAHiddenSlotHidesItsBoxUntilShown() {
  Harness harness;
  ContentSlot slot;
  Place(harness, slot);
  Expect(slot.Set(std::make_unique<Label>("First")).has_value());

  InTurns(harness,
          {[&slot] { slot.Hide(true); }, [&slot] { slot.Hide(false); }});

  std::vector<bool> hidden;
  for (const auto &box : SentOf<app::SetBox>(harness.Platform())) {
    if (box.node == 2) {
      hidden.push_back(box.hidden);
    }
  }
  Expect(hidden.size() >= 2 && hidden[hidden.size() - 2] && !hidden.back());
}

void TestContentSetInAHiddenSlotIsHiddenAtOnce() {
  Harness harness;
  ContentSlot slot;
  Place(harness, slot);
  slot.Hide(true);

  Expect(slot.Set(std::make_unique<Label>("First")).has_value());

  Expect(harness.Run() == 1);
  Expect(ParentOfText(harness, "First") == 2);
  Expect(LastFor<app::SetBox>(harness.Platform(), 2).hidden);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheContentSetGoesInTheSlotsBox();
  TestNewContentTakesTheOldContentsPlace();
  TestContentTheWindowRefusesKeepsTheOld();
  TestAHiddenSlotHidesItsBoxUntilShown();
  TestContentSetInAHiddenSlotIsHiddenAtOnce();
  return check_status();
}
