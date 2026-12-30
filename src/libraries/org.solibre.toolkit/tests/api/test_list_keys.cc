// Covers: toolkit-parts R6, R7, R8
//
// A list's selected row and its keys: what `SetSelected` refuses, the keys
// that select, scroll and reach no key handler while the keys are on, the
// pages by the rows the worker wants shown, type-ahead, and the one list of a
// window that has its keys on.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/list.h"
#include "solibre/toolkit/search_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are rows, keysyms and modifier bits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {
// jscpd:ignore-start (each case sets up a harness as the others do)

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Key;
using solibre::toolkit::List;
using solibre::toolkit::SearchField;
using solibre::toolkit::Window;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kPageDown = 0xff56;
constexpr std::uint32_t kEnd = 0xff57;
constexpr std::uint8_t kCtrl = 8;

app::Key KeyOf(std::uint32_t keysym, std::string text = "",
               std::uint8_t modifiers = 0) {
  return app::Key{.window = 1,
                  .keysym = keysym,
                  .text = std::move(text),
                  .pressed = true,
                  .repeat = false,
                  .modifiers = modifiers};
}

void TestASelectedRowIsSetReadAndRefusedOutOfRange() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(!list.Selected().has_value());
  Expect(Is(list.SetSelected(0), Error::kOutOfRange));
  Expect(list.SetRowCount(10).has_value());
  Expect(list.SetSelected(9).has_value());
  Expect(list.Selected() == std::optional<std::uint32_t>(9));
  Expect(Is(list.SetSelected(10), Error::kOutOfRange));
  Expect(list.Selected() == std::optional<std::uint32_t>(9));
  Expect(list.SetSelected(std::nullopt).has_value());
  Expect(!list.Selected().has_value());
  // A smaller count that takes the selected row away leaves none selected.
  Expect(list.SetSelected(7).has_value());
  Expect(list.SetRowCount(8).has_value());
  Expect(list.Selected() == std::optional<std::uint32_t>(7));
  Expect(list.SetRowCount(7).has_value());
  Expect(!list.Selected().has_value());
}

void TestWithTheKeysOffAKeyReachesTheKeyHandlerAndSelectsNothing() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(10).has_value());
  std::vector<std::uint32_t> heard;
  list.OnSelected([&heard](std::uint32_t row) { heard.push_back(row); });
  Expect(harness.Run({Messages(KeyOf(kEnd))}) == 1);
  Expect(heard.empty());
  Expect(!list.Selected().has_value());
}

// Home, End and the pages select, scroll, tell the handler and reach no key
// handler; the pages move by the rows the worker's range shows.
void TestTheKeysSelectScrollAndReachNoKeyHandlerWhileOn() {
  Harness harness;
  Window &window = harness.MakeWindow();
  auto made = window.SetContent(std::make_unique<List>());
  Expect(made.has_value());
  List &list = made->get();
  Expect(list.SetRowCount(100).has_value());
  Expect(list.SetKeysEnabled(true).has_value());
  std::vector<std::uint32_t> heard;
  list.OnSelected([&heard](std::uint32_t row) { heard.push_back(row); });
  std::vector<Key> reached;
  window.OnKey([&reached](const Key &key) { reached.push_back(key); });

  // 30 rows wanted: three boxes of ten rows.
  Expect(harness.Run({Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 0, .last = 29}),
                      Messages(KeyOf(kPageDown)), Messages(KeyOf(kPageDown)),
                      Messages(KeyOf(kEnd)), Messages(KeyOf(kHome)),
                      Messages(KeyOf(kHome, "", kCtrl))}) == 1);

  Expect((heard == std::vector<std::uint32_t>{0, 10, 99, 0}));
  Expect(list.Selected() == std::optional<std::uint32_t>(0));
  // Only the Ctrl+Home reached the handler.
  Expect(reached.size() == 1 && reached.front().keysym == kHome);
  const auto scrolls = SentOf<app::ScrollToRow>(harness.Platform());
  std::vector<std::uint32_t> rows;
  rows.reserve(scrolls.size());
  for (const auto &scroll : scrolls) {
    rows.push_back(scroll.row);
  }
  Expect((rows == std::vector<std::uint32_t>{0, 10, 99, 0}));
}

void TestOnlyOneListOfAWindowHasItsKeysOn() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  auto first = column.Add(std::make_unique<List>());
  auto second = column.Add(std::make_unique<List>());
  Expect(first.has_value() && second.has_value());
  Expect(first->get().SetKeysEnabled(true).has_value());
  Expect(Is(second->get().SetKeysEnabled(true), Error::kOutOfRange));
  // Turning the first's on again changes nothing, and off gives the room.
  Expect(first->get().SetKeysEnabled(true).has_value());
  Expect(first->get().SetKeysEnabled(false).has_value());
  Expect(second->get().SetKeysEnabled(true).has_value());
  Expect(Is(first->get().SetKeysEnabled(true), Error::kOutOfRange));
}

// Another node that takes keys, such as a search field, is no second list: the
// list's keys turn on and its End key selects.
void TestASearchFieldBesideTheListLeavesItsKeysOn() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  const auto search = column.Add(std::make_unique<SearchField>());
  auto made = column.Add(std::make_unique<List>());
  Expect(search.has_value() && made.has_value());
  List &list = made->get();
  Expect(list.SetRowCount(5).has_value());
  Expect(list.SetKeysEnabled(true).has_value());
  std::vector<std::uint32_t> heard;
  list.OnSelected([&heard](std::uint32_t row) { heard.push_back(row); });

  Expect(harness.Run({Messages(KeyOf(kEnd))}) == 1);

  Expect((heard == std::vector<std::uint32_t>{4}));
}

std::string NameOf(std::uint32_t row) {
  static const std::vector<std::string> kNames{"alpha", "Beta", "bravo"};
  return kNames.at(row);
}

void TestTypeAheadSelectsTheFirstRowThatStartsWithTheSearch() {
  Harness harness;
  Window &window = harness.MakeWindow();
  auto made = window.SetContent(std::make_unique<List>());
  Expect(made.has_value());
  List &list = made->get();
  Expect(list.SetRowCount(3).has_value());
  Expect(list.SetKeysEnabled(true).has_value());
  list.SetTypeAhead(NameOf);
  std::vector<std::uint32_t> heard;
  list.OnSelected([&heard](std::uint32_t row) { heard.push_back(row); });
  std::vector<Key> reached;
  window.OnKey([&reached](const Key &key) { reached.push_back(key); });

  Expect(harness.Run(
             {Messages(KeyOf(0x62, "b")), Messages(KeyOf(0x72, "r"))}) == 1);

  Expect((heard == std::vector<std::uint32_t>{1, 2}));
  Expect(reached.empty());
}

void TestTextReachesTheKeyHandlerWithNoTypeAhead() {
  Harness harness;
  Window &window = harness.MakeWindow();
  auto made = window.SetContent(std::make_unique<List>());
  Expect(made.has_value());
  Expect(made->get().SetRowCount(3).has_value());
  Expect(made->get().SetKeysEnabled(true).has_value());
  std::vector<Key> reached;
  window.OnKey([&reached](const Key &key) { reached.push_back(key); });

  Expect(harness.Run({Messages(KeyOf(0x62, "b"))}) == 1);

  Expect(reached.size() == 1);
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASelectedRowIsSetReadAndRefusedOutOfRange();
  TestWithTheKeysOffAKeyReachesTheKeyHandlerAndSelectsNothing();
  TestTheKeysSelectScrollAndReachNoKeyHandlerWhileOn();
  TestOnlyOneListOfAWindowHasItsKeysOn();
  TestASearchFieldBesideTheListLeavesItsKeysOn();
  TestTypeAheadSelectsTheFirstRowThatStartsWithTheSearch();
  TestTextReachesTheKeyHandlerWithNoTypeAhead();
  return check_status();
}
