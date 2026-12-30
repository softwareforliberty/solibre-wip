// Covers: toolkit-parts R6, R7, R8
//
// What a list's keys select: the first and last rows, the pages, and the row a
// typed search finds, against a clock the test moves.
#include "core/list_keys.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/ports.h"
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/types.h"

// The numbers are rows, keysyms and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Key;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;
using solibre::toolkit::detail::ListKeyResult;
using solibre::toolkit::detail::ListKeys;
using solibre::toolkit::detail::TimePoint;
using std::chrono::milliseconds;

constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kPageUp = 0xff55;
constexpr std::uint32_t kPageDown = 0xff56;
constexpr std::uint32_t kEnd = 0xff57;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr TimePoint kStart{};

Key Press(std::uint32_t keysym, std::string text = "",
          Modifiers modifiers = Modifiers::None()) {
  return Key{.keysym = keysym,
             .text = std::move(text),
             .pressed = true,
             .repeat = false,
             .modifiers = modifiers};
}

// Press the key with `rows` rows, `selected` selected and `shown` shown.
ListKeyResult Do(ListKeys &keys, const Key &key, std::uint32_t rows,
                 std::optional<std::uint32_t> selected = std::nullopt,
                 std::uint32_t shown = 10, TimePoint now = kStart) {
  return keys.Press(key, now, rows, selected, shown);
}

void TestHomeAndEndSelectTheFirstAndLastRow() {
  ListKeys keys;
  const auto home = Do(keys, Press(kHome), 50, 20);
  Expect(home.taken && home.select == std::optional<std::uint32_t>(0));
  const auto end = Do(keys, Press(kEnd), 50, 20);
  Expect(end.taken && end.select == std::optional<std::uint32_t>(49));
}

void TestThePagesMoveByTheRowsShownAndStopAtTheEnds() {
  ListKeys keys;
  Expect(Do(keys, Press(kPageDown), 50, 20, 7).select ==
         std::optional<std::uint32_t>(27));
  Expect(Do(keys, Press(kPageDown), 50, 45, 7).select ==
         std::optional<std::uint32_t>(49));
  Expect(Do(keys, Press(kPageUp), 50, 20, 7).select ==
         std::optional<std::uint32_t>(13));
  Expect(Do(keys, Press(kPageUp), 50, 3, 7).select ==
         std::optional<std::uint32_t>(0));
  // At least one row, whatever the box shows.
  Expect(Do(keys, Press(kPageDown), 50, 20, 0).select ==
         std::optional<std::uint32_t>(21));
}

void TestAPageWithNothingSelectedTakesTheFirstOrTheLastRow() {
  ListKeys keys;
  Expect(Do(keys, Press(kPageDown), 50).select ==
         std::optional<std::uint32_t>(0));
  Expect(Do(keys, Press(kPageUp), 50).select ==
         std::optional<std::uint32_t>(49));
}

void TestWithNoRowsTheKeysAreTakenAndSelectNothing() {
  ListKeys keys;
  for (const std::uint32_t keysym : {kHome, kEnd, kPageUp, kPageDown}) {
    const auto result = Do(keys, Press(keysym), 0);
    Expect(result.taken && !result.select.has_value());
  }
}

void TestAReleaseOrAnotherKeyOrACommandModifierIsNotTaken() {
  ListKeys keys;
  Key release = Press(kHome);
  release.pressed = false;
  Expect(!Do(keys, release, 50).taken);
  Expect(!Do(keys, Press(kReturn, "\r"), 50).taken);
  for (const Modifier held :
       {Modifier::kSuper, Modifier::kAlt, Modifier::kCtrl}) {
    Expect(!Do(keys, Press(kHome, "", Modifiers::None().With(held)), 50).taken);
  }
  // Shift alone is no command.
  Expect(
      Do(keys, Press(kHome, "", Modifiers::None().With(Modifier::kShift)), 50)
          .taken);
}

void TestARepeatOfAPressIsAPress() {
  ListKeys keys;
  Key repeat = Press(kPageDown);
  repeat.repeat = true;
  Expect(Do(keys, repeat, 50, 0, 5).select == std::optional<std::uint32_t>(5));
}

// The rows' text, from the row's number.
std::string Text(std::uint32_t row) {
  static const std::vector<std::string> kNames{"apple", "Banana", "berry",
                                               "cherry", "Çedilla"};
  return kNames.at(row);
}

void TestTypingSearchesTheRowsInOrderIgnoringAsciiCase() {
  ListKeys keys;
  keys.SetTypeAhead(Text);
  Expect(Do(keys, Press(0x62, "b"), 5).select ==
         std::optional<std::uint32_t>(1));
  // "be" now: the second row that starts with b no longer matches.
  Expect(Do(keys, Press(0x65, "e"), 5, 1).select ==
         std::optional<std::uint32_t>(2));
  // No row starts "bex": the selection stays.
  const auto none = Do(keys, Press(0x78, "x"), 5, 2);
  Expect(none.taken && !none.select.has_value());
}

void TestTheSearchStartsAgainASecondAfterTheLastPress() {
  ListKeys keys;
  keys.SetTypeAhead(Text);
  Expect(Do(keys, Press(0x62, "b"), 5, std::nullopt, 10, kStart).select ==
         std::optional<std::uint32_t>(1));
  // 999 ms later: "be".
  Expect(
      Do(keys, Press(0x65, "e"), 5, 1, 10, kStart + milliseconds{999}).select ==
      std::optional<std::uint32_t>(2));
  // 1,000 ms after the last press, "c" is a search of its own.
  Expect(Do(keys, Press(0x63, "c"), 5, 2, 10, kStart + milliseconds{1999})
             .select == std::optional<std::uint32_t>(3));
}

void TestOnlyTextThatIsNotAControlCharacterSearches() {
  ListKeys keys;
  keys.SetTypeAhead(Text);
  Expect(!Do(keys, Press(kReturn, "\r"), 5).taken);
  Expect(!Do(keys, Press(0xff08, "\b"), 5).taken);
  Expect(!Do(keys, Press(0xffe1, ""), 5).taken);
  Expect(!Do(keys, Press(0x62, "b", Modifiers::None().With(Modifier::kCtrl)), 5)
              .taken);
  Expect(Do(keys, Press(0x42, "B", Modifiers::None().With(Modifier::kShift)), 5)
             .select == std::optional<std::uint32_t>(1));
}

void TestTextIsNotTakenWithNoTypeAhead() {
  ListKeys keys;
  Expect(!Do(keys, Press(0x62, "b"), 5).taken);
}

void TestANonAsciiLetterMatchesOnlyItself() {
  ListKeys keys;
  keys.SetTypeAhead(Text);
  Expect(Do(keys, Press(0xc7, "Ç"), 5).select ==
         std::optional<std::uint32_t>(4));
  ListKeys lower;
  lower.SetTypeAhead(Text);
  const auto result = Do(lower, Press(0xe7, "ç"), 5);
  Expect(result.taken && !result.select.has_value());
}

// Rows that start with the ends of the ASCII letters and with a space.
std::string EdgeText(std::uint32_t row) {
  static const std::vector<std::string> kNames{"Alpha", "ab", " space", "Zulu",
                                               "zz"};
  return kNames.at(row);
}

void TestTheFirstAndTheLastLetterOfTheAlphabetMatchEitherCase() {
  ListKeys keys;
  keys.SetTypeAhead(EdgeText);
  Expect(Do(keys, Press(0x61, "a"), 5).select ==
         std::optional<std::uint32_t>(0));
  ListKeys upper_a;
  upper_a.SetTypeAhead(EdgeText);
  Expect(Do(upper_a, Press(0x41, "A"), 5).select ==
         std::optional<std::uint32_t>(0));
  ListKeys lower_z;
  lower_z.SetTypeAhead(EdgeText);
  Expect(Do(lower_z, Press(0x7a, "z"), 5).select ==
         std::optional<std::uint32_t>(3));
  ListKeys upper_z;
  upper_z.SetTypeAhead(EdgeText);
  Expect(Do(upper_z, Press(0x5a, "Z"), 5).select ==
         std::optional<std::uint32_t>(3));
}

void TestARowTheSizeOfTheSearchMatches() {
  ListKeys keys;
  keys.SetTypeAhead(EdgeText);
  Expect(Do(keys, Press(0x61, "ab"), 5).select ==
         std::optional<std::uint32_t>(1));
  // One more character than the row has matches nothing.
  ListKeys longer;
  longer.SetTypeAhead(EdgeText);
  const auto none = Do(longer, Press(0x61, "abc"), 5);
  Expect(none.taken && !none.select.has_value());
}

void TestASpaceIsTextToSearchBy() {
  ListKeys keys;
  keys.SetTypeAhead(EdgeText);
  const auto result = Do(keys, Press(0x20, " "), 5);
  Expect(result.taken && result.select == std::optional<std::uint32_t>(2));
}

void TestAPageDownWithMoreRowsShownThanThereAreTakesTheLastRow() {
  ListKeys keys;
  Expect(Do(keys, Press(kPageDown), 5, 0, 10).select ==
         std::optional<std::uint32_t>(4));
  Expect(Do(keys, Press(kPageDown), 5, 0, 4).select ==
         std::optional<std::uint32_t>(4));
  Expect(Do(keys, Press(kPageDown), 5, 0, 3).select ==
         std::optional<std::uint32_t>(3));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestHomeAndEndSelectTheFirstAndLastRow();
  TestThePagesMoveByTheRowsShownAndStopAtTheEnds();
  TestAPageWithNothingSelectedTakesTheFirstOrTheLastRow();
  TestWithNoRowsTheKeysAreTakenAndSelectNothing();
  TestAReleaseOrAnotherKeyOrACommandModifierIsNotTaken();
  TestARepeatOfAPressIsAPress();
  TestTypingSearchesTheRowsInOrderIgnoringAsciiCase();
  TestTheSearchStartsAgainASecondAfterTheLastPress();
  TestOnlyTextThatIsNotAControlCharacterSearches();
  TestTextIsNotTakenWithNoTypeAhead();
  TestANonAsciiLetterMatchesOnlyItself();
  TestTheFirstAndTheLastLetterOfTheAlphabetMatchEitherCase();
  TestARowTheSizeOfTheSearchMatches();
  TestASpaceIsTextToSearchBy();
  TestAPageDownWithMoreRowsShownThanThereAreTakesTheLastRow();
  return check_status();
}
