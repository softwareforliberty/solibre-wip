// Covers: basic-widgets R2, R11, R12, R13
//
// The group box over a fake worker: its title and name, and its content.
// jscpd:ignore-start (each test names the headers it uses)
#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
// jscpd:ignore-end

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/group_box.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/window.h"

// The numbers are the title's limits and node ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::GroupBox;
using solibre::toolkit::Label;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::ParentOf;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

void TestATitleIsOneTo255BytesOfDisplayTextOrNone() {
  Expect(Is(GroupBox::Make(""), Error::kOutOfRange));
  Expect(Is(GroupBox::Make(std::string(256, 'a')), Error::kOutOfRange));
  Expect(Is(GroupBox::Make("\xff"), Error::kOutOfRange));
  Expect(GroupBox::Make(std::string(255, 'a')).has_value());
  Expect(GroupBox::Make(std::nullopt).has_value());
}

// A group box titled `title`, the content of a new window: node 1.
GroupBox &Place(Harness &harness, const std::optional<std::string> &title) {
  auto made = GroupBox::Make(title);
  Expect(made.has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(*made));
  Expect(placed.has_value());
  return placed->get();
}

// The node whose text is `text`, or 0 when no node shows it.
std::uint32_t NodeWithText(Harness &harness, const std::string &text) {
  const auto shown = SentOf<app::SetText>(harness.Platform());
  const auto found = std::ranges::find(shown, text, &app::SetText::text);
  return found == shown.end() ? 0 : found->node;
}

void TestTheTitleSitsInTheGroupAboveItsBox() {
  Harness harness;
  (void)Place(harness, "Sound");

  Expect(harness.Run() == 1);

  const std::uint32_t label = NodeWithText(harness, "Sound");
  Expect(label != 0 && ParentOf(harness, ParentOf(harness, label)) == 1);
}

// The group's node, as the worker was last told of it.
app::Item GroupItem(Harness &harness) {
  return LastFor<app::SetBox>(harness.Platform(), 1).item;
}

void TestTheGroupIsNamedByItsTitle() {
  Harness harness;
  (void)Place(harness, "Sound");

  Expect(harness.Run() == 1);

  Expect(GroupItem(harness).role == "group");
  Expect(GroupItem(harness).label == "Sound");
}

// The nodes of a group box placed as the window's content: the root, 1, then
// the title's row and its text.
constexpr std::uint32_t kTitleRow = 2;

void TestWithoutATitleThereIsNoTitleLineOrName() {
  Harness harness;
  (void)Place(harness, std::nullopt);

  Expect(harness.Run() == 1);

  Expect(ParentOf(harness, kTitleRow) == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), kTitleRow).hidden);
  Expect(GroupItem(harness).label.empty());
}

void TestTheTitleIsReadBackAndReplaced() {
  Harness harness;
  GroupBox &box = Place(harness, "Sound");
  Expect(box.Title() == "Sound");
  Expect(box.SetTitle("Video").has_value());
  Expect(box.Title() == "Video");

  Expect(harness.Run() == 1);

  Expect(NodeWithText(harness, "Video") != 0);
  Expect(GroupItem(harness).label == "Video");
}

void TestABoxMadeWithoutATitleShowsOneGivenLater() {
  Harness harness;
  GroupBox &box = Place(harness, std::nullopt);
  Expect(box.SetTitle("Sound").has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetBox>(harness.Platform(), kTitleRow).hidden);
  Expect(NodeWithText(harness, "Sound") != 0);
  Expect(GroupItem(harness).label == "Sound");
}

void TestARefusedTitleChangesNothing() {
  Harness harness;
  GroupBox &box = Place(harness, "Sound");
  Expect(Is(box.SetTitle(""), Error::kOutOfRange));
  Expect(Is(box.SetTitle(std::string(256, 'a')), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(box.Title() == "Sound");
  Expect(GroupItem(harness).label == "Sound");
}

void TestANameTheAppGivesStaysWhateverTheTitle() {
  Harness harness;
  GroupBox &box = Place(harness, "Sound");
  Expect(box.SetLabel("Output").has_value());
  Expect(box.SetTitle("Video").has_value());

  Expect(harness.Run() == 1);

  Expect(GroupItem(harness).label == "Output");
}

void TestATitleTakenAwayTakesItsLineAndNameWithIt() {
  Harness harness;
  GroupBox &box = Place(harness, "Sound");
  Expect(box.SetTitle(std::nullopt).has_value());

  Expect(harness.Run() == 1);

  Expect(!box.Title().has_value());
  Expect(LastFor<app::SetBox>(harness.Platform(), kTitleRow).hidden);
  Expect(GroupItem(harness).label.empty());
}

void TestTheContentSetGoesInTheBoxUnderTheTitle() {
  Harness harness;
  GroupBox &box = Place(harness, "Sound");

  Expect(box.SetContent(std::make_unique<Label>("First")).has_value());

  Expect(harness.Run() == 1);
  const std::uint32_t slot = ParentOf(harness, NodeWithText(harness, "First"));
  Expect(slot != kTitleRow && ParentOf(harness, slot) == 1);
}

void TestNewContentTakesTheOldContentsPlace() {
  Harness harness;
  GroupBox &box = Place(harness, "Sound");
  Expect(box.SetContent(std::make_unique<Label>("First")).has_value());

  Expect(box.SetContent(std::make_unique<Label>("Second")).has_value());

  Expect(harness.Run() == 1);
  Expect(NodeWithText(harness, "First") == 0);
  Expect(NodeWithText(harness, "Second") != 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATitleIsOneTo255BytesOfDisplayTextOrNone();
  TestTheTitleSitsInTheGroupAboveItsBox();
  TestTheGroupIsNamedByItsTitle();
  TestWithoutATitleThereIsNoTitleLineOrName();
  TestTheTitleIsReadBackAndReplaced();
  TestABoxMadeWithoutATitleShowsOneGivenLater();
  TestARefusedTitleChangesNothing();
  TestANameTheAppGivesStaysWhateverTheTitle();
  TestATitleTakenAwayTakesItsLineAndNameWithIt();
  TestTheContentSetGoesInTheBoxUnderTheTitle();
  TestNewContentTakesTheOldContentsPlace();
  return check_status();
}
