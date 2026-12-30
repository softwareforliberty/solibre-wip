// Covers: toolkit-parts R22
//
// The search field through the public API: a text field with the placeholder
// `Search` and a clear button, a region that takes no focus, shown while the
// field holds text; a click on it and Escape in the focused field empty the
// field, telling `OnEdited` only when the text changes, and Escape also
// `OnEscape`.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/search_field.h"
// jscpd:ignore-end

// The numbers are ids and keysyms: the row is node 1, its field node 2, and
// the clear button, when there is one, node 3 with its text 4 and its region 5.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::SearchField;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using solibre::toolkit::testing::SubmitField;
// jscpd:ignore-end

constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kField = 2;
constexpr std::uint32_t kRegion = 5;

// What the field's handlers heard, in order.
struct Heard {
  std::vector<std::string> edits;
  int escapes = 0;
};

void Listen(SearchField &search, Heard &heard) {
  search.OnEdited(
      [&heard](const std::string &text) -> std::optional<std::string> {
        heard.edits.push_back(text);
        return std::nullopt;
      });
  search.OnEscape([&heard] { ++heard.escapes; });
}

// A search field holding `abc` that `heard` hears.
SearchField &Filled(Harness &harness, Heard &heard) {
  SearchField &search = ContentOf<SearchField>(harness);
  Listen(search, heard);
  Expect(search.SetText("abc").has_value());
  return search;
}

app::Key EscapePressed() {
  return app::Key{.window = 1,
                  .keysym = kEscape,
                  .text = "",
                  .pressed = true,
                  .repeat = false};
}

// The search field given the keyboard focus.
app::FieldFocus FieldFocused() {
  return app::FieldFocus{.window = 1, .node = kField, .focused = true};
}

void TestASearchFieldIsAFieldInARowWithTheSearchPlaceholder() {
  Harness harness;
  (void)ContentOf<SearchField>(harness);

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(outer.item.width == 160 && outer.direction == app::Direction::kRow);
  Expect(outer.gap == "4" && outer.align == app::Align::kCentre);
  const auto field = LastFor<app::SetField>(harness.Platform(), kField);
  Expect(field.placeholder == "Search" && field.item.grow == 1);
  // No clear button while the field holds no text.
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 2);
}

void TestTheClearButtonIsARegionOfTwentyByTwentyWithACross() {
  Harness harness;
  SearchField &search = ContentOf<SearchField>(harness);
  Expect(search.SetText("abc").has_value());

  Expect(harness.Run() == 1);

  const auto nodes = SentOf<app::NodeAdd>(harness.Platform());
  Expect(nodes.size() == 5);
  Expect(nodes.at(2).parent == 1 && nodes.at(2).kind == app::NodeKind::kBox);
  Expect(nodes.at(3).parent == 3 && nodes.at(3).kind == app::NodeKind::kText);
  // A region takes no focus and is no stop of Tab; a button would be.
  Expect(nodes.at(4).parent == 3 && nodes.at(4).kind == app::NodeKind::kRegion);
  const auto box = LastFor<app::SetBox>(harness.Platform(), 3);
  Expect(box.item.width == 20 && box.item.height == 20);
  const auto cross = LastFor<app::SetText>(harness.Platform(), 4);
  Expect(cross.text == "\xC3\x97");
  const auto region = LastFor<app::SetRegion>(harness.Platform(), kRegion);
  Expect(region.item.label == "Clear" && region.item.role == "button");
  Expect(region.item.width == 20 && region.item.height == 20);
}

void TestTheClearButtonFollowsTheTextWhateverChangedIt() {
  Harness harness;
  SearchField &search = ContentOf<SearchField>(harness);
  Expect(search.SetText("abc").has_value());
  InTurns(
      harness,
      {[] {}, [&harness] { EditField(harness, 1, kField, "abc", ""); }, [] {}});
  Expect(SentOf<app::NodeRemove>(harness.Platform()).size() == 1);
  Expect(SentOf<app::NodeRemove>(harness.Platform()).at(0).node == 3);

  Harness second;
  const SearchField &other = ContentOf<SearchField>(second);
  InTurns(second,
          {[] {}, [&second] { EditField(second, 1, kField, "", "x"); }, [] {}});
  Expect(SentOf<app::NodeAdd>(second.Platform()).size() == 5);
  Expect(other.Text() == "x");
}

void TestAClickOnTheClearButtonEmptiesTheFieldAndTellsOnEdited() {
  Harness harness;
  Heard heard;
  const SearchField &search = Filled(harness, heard);

  Expect(harness.Run({Messages(app::Region{.window = 1,
                                           .region = kRegion,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1})}) == 1);

  Expect(search.Text().empty());
  Expect(heard.edits == std::vector<std::string>{""});
  Expect(heard.escapes == 0);
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text.empty());
  Expect(SentOf<app::NodeRemove>(harness.Platform()).size() == 1);
}

void TestEscapeInTheFocusedFieldEmptiesItAndCallsBothHandlers() {
  Harness harness;
  Heard heard;
  const SearchField &search = Filled(harness, heard);

  Expect(harness.Run({Messages(FieldFocused()), Messages(EscapePressed())}) ==
         1);

  Expect(search.Text().empty());
  Expect(heard.edits == std::vector<std::string>{""});
  Expect(heard.escapes == 1);
}

void TestEscapeInAnEmptyFieldCallsOnlyOnEscape() {
  Harness harness;
  SearchField &search = ContentOf<SearchField>(harness);
  Heard heard;
  Listen(search, heard);

  Expect(harness.Run({Messages(FieldFocused()), Messages(EscapePressed())}) ==
         1);

  Expect(heard.edits.empty());
  Expect(heard.escapes == 1);
}

void TestEscapeWithoutTheFieldsFocusDoesNothing() {
  Harness harness;
  Heard heard;
  const SearchField &search = Filled(harness, heard);

  Expect(harness.Run({Messages(EscapePressed())}) == 1);

  Expect(search.Text() == "abc");
  Expect(heard.edits.empty() && heard.escapes == 0);
}

void TestATextFieldsCallsReachTheField() {
  Harness harness;
  SearchField &search = ContentOf<SearchField>(harness);
  Expect(search.SetPlaceholder("Find").has_value());
  Expect(search.SetMaxLength(5).has_value());
  Expect(search.SetEnabled(false).has_value());
  int submits = 0;
  search.OnSubmitted([&submits] { ++submits; });

  InTurns(harness,
          {[] {}, [&harness] { SubmitField(harness, 1, kField); }, [] {}});

  const auto field = LastFor<app::SetField>(harness.Platform(), kField);
  Expect(field.placeholder == "Find" && field.max_length == 5);
  Expect(field.item.enabled);
  Expect(!LastFor<app::SetBox>(harness.Platform(), 1).item.enabled);
  Expect(submits == 1);
}

// Covers: toolkit-polish R55: the setting is the field's, which takes the
// focus; the row keeps its own.
void TestTheFocusRingSettingIsSentOnTheField() {
  Harness harness;
  SearchField &search = ContentOf<SearchField>(harness);
  Expect(search.SetFocusRing(false).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetField>(harness.Platform(), kField).item.focus_ring);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).item.focus_ring);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestTheFocusRingSettingIsSentOnTheField();
  TestASearchFieldIsAFieldInARowWithTheSearchPlaceholder();
  TestTheClearButtonIsARegionOfTwentyByTwentyWithACross();
  TestTheClearButtonFollowsTheTextWhateverChangedIt();
  TestAClickOnTheClearButtonEmptiesTheFieldAndTellsOnEdited();
  TestEscapeInTheFocusedFieldEmptiesItAndCallsBothHandlers();
  TestEscapeInAnEmptyFieldCallsOnlyOnEscape();
  TestEscapeWithoutTheFieldsFocusDoesNothing();
  TestATextFieldsCallsReachTheField();
  return check_status();
}
