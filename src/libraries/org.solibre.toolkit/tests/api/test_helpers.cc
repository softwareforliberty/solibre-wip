// Covers: toolkit-parts R36, R18
//
// The toolkit's helpers: `Ignore`, `All` and `FirstError`, `AddTo`, `Label`'s
// `Body` and `Styled`, and the card layout a dialog's window is made of.
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/card_layout.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/container.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/types.h"

// The numbers are node ids and the scene's limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::AddButtonRow;
using solibre::toolkit::AddTo;
using solibre::toolkit::All;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::FirstError;
using solibre::toolkit::Ignore;
// jscpd:ignore-start (each test names the names it uses)
using solibre::toolkit::Label;
using solibre::toolkit::Metric;
using solibre::toolkit::SetCardContent;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
// jscpd:ignore-end

using Step = std::expected<void, Error>;

void TestIgnoreTakesAResultOfAnyValueAndABool() {
  Ignore(Step{});
  Ignore(Step{std::unexpected(Error::kOutOfRange)});
  Ignore(std::expected<int, Error>{3});
  Ignore(std::expected<int, Error>{std::unexpected(Error::kTooLong)});
  Ignore(true);
  Ignore(false);
}

void TestAllGivesTheFirstErrorOfItsStepsOrSuccess() {
  Expect(All({}).has_value());
  Expect(All({Step{}, Step{}}).has_value());
  Expect(Is(All({Step{}, Step{std::unexpected(Error::kTooLong)},
                 Step{std::unexpected(Error::kOutOfRange)}}),
            Error::kTooLong));
}

void TestFirstErrorIsTheErrorOfTheFirstResultThatFailedOrNone() {
  const std::expected<int, Error> fine = 1;
  const std::expected<int, Error> first = std::unexpected(Error::kTooDeep);
  const Step second = std::unexpected(Error::kTooLong);
  Expect(!FirstError(fine, Step{}).has_value());
  Expect(FirstError(fine, first, second) ==
         std::optional<Error>(Error::kTooDeep));
  Expect(FirstError(fine, second) == std::optional<Error>(Error::kTooLong));
}

void TestAddToGivesTheChildAsItsOwnTypeUnderItsParent() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  const auto label = AddTo(column, std::make_unique<Label>("Hello"));
  Expect(label.has_value());
  Expect(label->get().Text() == "Hello");
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "Hello");
}

void TestAMetricOfUnitsHoldsThem() {
  Expect(Metric::Units(7).units == 7);
  Expect(Metric::Units(7).role.empty());
}

void TestABodyLabelHasTheBodyFontAndTheColor() {
  Harness harness;
  auto label = Label::Body("Quiet", "text.secondary");
  Expect(label.has_value());
  Expect((*label)->Text() == "Quiet");
  Expect(harness.MakeWindow().SetContent(std::move(*label)).has_value());
  Expect(harness.Run() == 1);
  const auto set = LastFor<app::SetText>(harness.Platform(), 1);
  Expect(set.font == "font.body" && set.colour == "text.secondary");
}

void TestAStyledLabelHasTheFontAndTheColor() {
  Harness harness;
  auto label = Label::Styled("Big", "font.title", "text.title");
  Expect(label.has_value());
  Expect(harness.MakeWindow().SetContent(std::move(*label)).has_value());
  Expect(harness.Run() == 1);
  const auto set = LastFor<app::SetText>(harness.Platform(), 1);
  Expect(set.font == "font.title" && set.colour == "text.title");
}

void TestAStyledLabelRefusesAValueOutsideItsRange() {
  Expect(Is(Label::Styled("x", std::string(65, 'a'), "text.title"),
            Error::kOutOfRange));
  Expect(Is(Label::Body("x", std::string(65, 'a')), Error::kOutOfRange));
}

void TestTheCardContentIsAPaddedFilledColumnEndingInARowOfButtons() {
  Harness harness;
  const auto card = SetCardContent(harness.MakeWindow());
  Expect(card.has_value());
  Expect(AddButtonRow(card->get()).has_value());
  Expect(harness.Run() == 1);

  const auto column = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(column.container.padding_top == "card.padding");
  Expect(column.container.padding_left == "card.padding");
  Expect(column.gap == "card.gap");
  Expect(column.container.fill == "card.fill");
  Expect(column.align == app::Align::kStretch);
  const auto buttons = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(buttons.justify == app::Justify::kEnd);
  Expect(buttons.gap == "card.gap");
  Expect(buttons.direction == app::Direction::kRow);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestIgnoreTakesAResultOfAnyValueAndABool();
  TestAllGivesTheFirstErrorOfItsStepsOrSuccess();
  TestFirstErrorIsTheErrorOfTheFirstResultThatFailedOrNone();
  TestAddToGivesTheChildAsItsOwnTypeUnderItsParent();
  TestAMetricOfUnitsHoldsThem();
  TestABodyLabelHasTheBodyFontAndTheColor();
  TestAStyledLabelHasTheFontAndTheColor();
  TestAStyledLabelRefusesAValueOutsideItsRange();
  TestTheCardContentIsAPaddedFilledColumnEndingInARowOfButtons();
  return check_status();
}
