// Covers: basic-widgets R2, R30, R31, R32, R33, R34
//
// `InputDialog` through the public API, over a fake worker: its window, text,
// field and buttons, its options and check, what answers it with what, and
// what it refuses.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/input_dialog.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, keysyms and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::InputDialog;
using solibre::toolkit::InputDialogOptions;
using solibre::toolkit::Window;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::ChildrenOf;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using solibre::toolkit::testing::SubmitField;
// jscpd:ignore-end

void TestItIsAWindowOf420By208ThatCannotBeResized() {
  Harness harness;
  const auto shown = InputDialog::Show(harness.App(), std::nullopt, "Rename",
                                       "New name for “a.csv”:");
  Expect(shown.has_value());

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 1);
  for (const auto &made : SentOf<app::CreateWindow>(harness.Platform())) {
    Expect(made.title == "Rename" && !made.resizable);
    Expect(made.width == 420 && made.height == 208);
  }
}

// The nodes: the card column is node 1, its text 2, the field 3, the row of
// buttons 4, and each button a node and its text.
constexpr std::uint32_t kText = 2;
constexpr std::uint32_t kField = 3;
constexpr std::uint32_t kRow = 4;
constexpr std::uint32_t kCancel = 5;
constexpr std::uint32_t kOk = 7;

void TestItHoldsItsTextThenAFieldThenCancelAndOk() {
  Harness harness;
  Expect(InputDialog::Show(harness.App(), std::nullopt, "T", "New name:")
             .has_value());

  Expect(harness.Run() == 1);

  Expect(ChildrenOf(harness, 1) ==
         (std::vector<std::uint32_t>{kText, kField, kRow}));
  Expect(ChildrenOf(harness, kRow) ==
         (std::vector<std::uint32_t>{kCancel, kOk}));
  Expect(LastFor<app::SetText>(harness.Platform(), kText).text == "New name:");
  Expect(LastFor<app::SetField>(harness.Platform(), kField).text.empty());
  Expect(LastFor<app::SetButton>(harness.Platform(), kCancel).item.label ==
         "Cancel");
  Expect(LastFor<app::SetButton>(harness.Platform(), kOk).item.label == "OK");
}

// A name holds 256 bytes and a dialog's text 4,096, so the name is cut.
void TestItsFieldIsNamedByTheText() {
  Harness harness;
  const std::string text(300, 'a');
  Expect(InputDialog::Show(harness.App(), std::nullopt, "T", text).has_value());

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetField>(harness.Platform(), kField).item.label ==
         std::string(256, 'a'));
}

void TestItsFieldAsksForTheFocus() {
  Harness harness;
  Expect(InputDialog::Show(harness.App(), std::nullopt, "T", "x").has_value());

  Expect(harness.Run() == 1);

  const auto focus = SentOf<app::FocusField>(harness.Platform());
  Expect(focus.size() == 1);
  Expect(!focus.empty() && focus.front().node == kField);
}

void TestItsButtonsTakeTheAppsWords() {
  Harness harness;
  const std::string longest(64, 'w');
  Expect(InputDialog::Show(harness.App(), std::nullopt, "T", "x",
                           {.ok = longest, .cancel = "n"})
             .has_value());

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetButton>(harness.Platform(), kCancel).item.label ==
         "n");
  Expect(LastFor<app::SetButton>(harness.Platform(), kOk).item.label ==
         longest);
}

// Expects each of `bad` to be refused.
void ExpectRefused(Harness &harness,
                   const std::vector<InputDialogOptions> &bad) {
  for (const InputDialogOptions &options : bad) {
    Expect(Is(InputDialog::Show(harness.App(), std::nullopt, "T", "x", options),
              Error::kOutOfRange));
  }
}

void TestAWordOrTitleOutsideItsLimitsIsRefusedShowingNothing() {
  Harness harness;
  const std::string too_long(65, 'w');
  ExpectRefused(
      harness,
      {{.ok = ""}, {.ok = too_long}, {.cancel = ""}, {.cancel = too_long}});
  Expect(Is(InputDialog::Show(harness.App(), std::nullopt, "", "x"),
            Error::kOutOfRange));
  Window &unshown = harness.MakeWindow();
  Expect(Is(InputDialog::Show(harness.App(), std::ref(unshown), "T", "x"),
            Error::kOutOfRange));

  Expect(harness.Run() == 1);

  // The owner alone.
  Expect(harness.Platform().Count<app::CreateWindow>() == 1);
}

using Answers = std::vector<std::optional<std::string>>;

// Shows an input dialog of `options`, owned by `owner`, whose answers
// `answers` takes, and gives the dialog.
InputDialog &Ask(
    Harness &harness, Answers &answers, const InputDialogOptions &options = {},
    std::optional<std::reference_wrapper<Window>> owner = std::nullopt) {
  const auto shown = InputDialog::Show(harness.App(), owner, "T", "x", options);
  Expect(shown.has_value());
  InputDialog &dialog = shown->get();
  dialog.OnAnswer([&answers](const std::optional<std::string> &answer) {
    answers.push_back(answer);
  });
  return dialog;
}

app::Region Click(std::uint32_t node) {
  return {.window = 1,
          .region = node,
          .kind = app::RegionKind::kClicked,
          .count = 1};
}

// Edits the field to `text`, then sends `after` in the next turn.
void EditThen(Harness &harness, const std::string &text, const Batch &after) {
  InTurns(harness,
          {[] {}, [&] { EditField(harness, 1, kField, "", text); }, [] {}},
          {Messages(), after});
}

void TestOkAnswersWithTheTextAtThePressAndClosesTheDialog() {
  Harness harness;
  Answers answers;
  Ask(harness, answers);

  EditThen(harness, "b.csv", Messages(Click(kOk)));

  Expect(answers == Answers{"b.csv"});
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestCancelAnswersNone() {
  Harness harness;
  Answers answers;
  Ask(harness, answers);

  EditThen(harness, "b.csv", Messages(Click(kCancel)));

  Expect(answers == Answers{std::nullopt});
}

void TestEveryWayOutAnswersNone() {
  const std::vector<Batch> ways{Messages(app::Key{.window = 1,
                                                  .keysym = 0xff1b,
                                                  .text = "",
                                                  .pressed = true,
                                                  .repeat = false}),
                                // The close button and Super+W alike.
                                Messages(app::Close{1})};
  for (const Batch &way : ways) {
    Harness harness;
    Answers answers;
    Ask(harness, answers);

    EditThen(harness, "b.csv", way);

    Expect(answers == Answers{std::nullopt});
    Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
  }
}

void TestTheOwnerClosingAnswersNone() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  Answers answers;

  InTurns(harness,
          {[] {}, [&] { Ask(harness, answers, {}, std::ref(owner)); }, [] {},
           [] {}},
          {Messages(), Messages(app::Close{1})});

  Expect(answers == Answers{std::nullopt});
  Expect(harness.Platform().Count<app::DestroyWindow>() == 2);
}

// A field keeps its Enter from the window, so it passes it on itself.
void TestEnterInTheFieldAnswersWithItsText() {
  Harness harness;
  Answers answers;
  Ask(harness, answers);

  InTurns(harness, {[] {}, [&] { EditField(harness, 1, kField, "", "c.csv"); },
                    [&] { SubmitField(harness, 1, kField); }, [] {}});

  Expect(answers == Answers{"c.csv"});
}

void TestItAnswersOnceHoweverManyPressesCame() {
  Harness harness;
  Answers answers;
  Ask(harness, answers);

  EditThen(harness, "d", Messages(Click(kOk), Click(kCancel), Click(kOk)));

  Expect(answers == Answers{"d"});
}

void TestCloseCallsNoHandler() {
  Harness harness;
  Answers answers;
  InputDialog &dialog = Ask(harness, answers);

  InTurns(harness, {[] {}, [&dialog] { dialog.Close(); }, [] {}});

  Expect(answers.empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

// The field as the app last set it, after showing a dialog of `options`.
app::SetField FieldOf(const InputDialogOptions &options) {
  Harness harness;
  Expect(InputDialog::Show(harness.App(), std::nullopt, "T", "x", options)
             .has_value());
  Expect(harness.Run() == 1);
  return LastFor<app::SetField>(harness.Platform(), kField);
}

void TestTheFieldStartsWithTheStartingText() {
  Expect(FieldOf({.start = "a.csv"}).text == "a.csv");
}

void TestTheFieldShowsThePlaceholderAndKeepsItsName() {
  const app::SetField field = FieldOf({.placeholder = "Name"});

  Expect(field.placeholder == "Name");
  Expect(field.item.label == "x");
}

void TestTheFieldHoldsTheMaximumLengthAsked() {
  Expect(FieldOf({.max_length = 8}).max_length == 8);
}

void TestAFieldOptionOutsideItsLimitsIsRefusedShowingNothing() {
  Harness harness;
  ExpectRefused(harness, {{.start = std::string(1025, 'a')},
                          {.start = "abc", .max_length = 2},
                          {.placeholder = std::string(257, 'a')},
                          {.max_length = 0},
                          {.max_length = 1025}});

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 0);
}

// A check that accepts a text ending in ".csv", and keeps each text it saw.
InputDialogOptions CsvOnly(std::vector<std::string> &seen) {
  return {.check = [&seen](const std::string &text) {
    seen.push_back(text);
    return text.ends_with(".csv");
  }};
}

// Whether the default button was last sent enabled.
bool OkIsEnabled(Harness &harness) {
  return LastFor<app::SetButton>(harness.Platform(), kOk).item.enabled;
}

void TestTheCheckRunsForTheStartingTextAndDisablesOk() {
  Harness harness;
  std::vector<std::string> seen;
  InputDialogOptions options = CsvOnly(seen);
  options.start = "a.txt";
  Expect(InputDialog::Show(harness.App(), std::nullopt, "T", "x", options)
             .has_value());

  Expect(harness.Run() == 1);

  Expect(seen == std::vector<std::string>{"a.txt"});
  Expect(!OkIsEnabled(harness));
}

// A `std::function` that holds nothing, as an app passing on one it never set
// gives, is no check.
void TestAnEmptyCheckIsNoCheck() {
  Harness harness;
  const std::function<bool(const std::string &)> unset;
  Expect(
      InputDialog::Show(harness.App(), std::nullopt, "T", "x", {.check = unset})
          .has_value());

  Expect(harness.Run() == 1);

  Expect(OkIsEnabled(harness));
}

void TestTheCheckRunsAfterEachEdit() {
  Harness harness;
  std::vector<std::string> seen;
  Expect(InputDialog::Show(harness.App(), std::nullopt, "T", "x", CsvOnly(seen))
             .has_value());

  InTurns(harness,
          {[] {}, [&] { EditField(harness, 1, kField, "", "b"); },
           [&] { EditField(harness, 1, kField, "b", "b.csv"); }, [] {}});

  Expect(seen == (std::vector<std::string>{"", "b", "b.csv"}));
  Expect(OkIsEnabled(harness));
}

void TestWhileTheCheckSaysNoEnterAnswersNothing() {
  Harness harness;
  Answers answers;
  Ask(harness, answers,
      {.check = [](const std::string & /*text*/) { return false; }});

  // In the field, and with the focus elsewhere.
  InTurns(harness, {[] {}, [&] { SubmitField(harness, 1, kField); }, [] {}},
          {Messages(), Messages(app::Key{.window = 1,
                                         .keysym = 0xff0d,
                                         .text = "\r",
                                         .pressed = true,
                                         .repeat = false})});

  Expect(answers.empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

// A click the worker had sent before OK went disabled still arrives.
void TestAClickOnOkAfterARefusedEditAnswersNothing() {
  Harness harness;
  Answers answers;
  std::vector<std::string> seen;
  InputDialogOptions options = CsvOnly(seen);
  options.start = "a.csv";
  Ask(harness, answers, options);

  InTurns(harness,
          {[] {}, [&] { EditField(harness, 1, kField, "a.csv", "a"); }, [] {}},
          {Messages(), Messages(Click(kOk))});

  Expect(answers.empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

// Fills the turn's changes with the boxes of a column in a window of its own.
void FillTheTurn(Column &column) {
  while (column.Add(std::make_unique<Box>()).has_value()) {
  }
}

// OK can't be drawn disabled in a full turn, and still answers nothing.
void TestOkTheDialogCouldNotDisableAnswersNothing() {
  Harness harness;
  Answers answers;
  std::vector<std::string> seen;
  InputDialogOptions options = CsvOnly(seen);
  options.start = "a.csv";
  Ask(harness, answers, options);
  auto &column = ContentOf<Column>(harness);

  InTurns(harness,
          {[] {},
           [&] {
             FillTheTurn(column);
             EditField(harness, 1, kField, "a.csv", "a");
           },
           [&] { SubmitField(harness, 1, kField); }, [] {}},
          {Messages(), Messages(), Messages(Click(kOk))});

  Expect(OkIsEnabled(harness));
  Expect(answers.empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestItIsAWindowOf420By208ThatCannotBeResized();
  TestItHoldsItsTextThenAFieldThenCancelAndOk();
  TestItsFieldIsNamedByTheText();
  TestItsFieldAsksForTheFocus();
  TestItsButtonsTakeTheAppsWords();
  TestAWordOrTitleOutsideItsLimitsIsRefusedShowingNothing();
  TestOkAnswersWithTheTextAtThePressAndClosesTheDialog();
  TestCancelAnswersNone();
  TestEveryWayOutAnswersNone();
  TestTheOwnerClosingAnswersNone();
  TestEnterInTheFieldAnswersWithItsText();
  TestItAnswersOnceHoweverManyPressesCame();
  TestCloseCallsNoHandler();
  TestTheFieldStartsWithTheStartingText();
  TestTheFieldShowsThePlaceholderAndKeepsItsName();
  TestTheFieldHoldsTheMaximumLengthAsked();
  TestAFieldOptionOutsideItsLimitsIsRefusedShowingNothing();
  TestTheCheckRunsForTheStartingTextAndDisablesOk();
  TestAnEmptyCheckIsNoCheck();
  TestTheCheckRunsAfterEachEdit();
  TestWhileTheCheckSaysNoEnterAnswersNothing();
  TestAClickOnOkAfterARefusedEditAnswersNothing();
  TestOkTheDialogCouldNotDisableAnswersNothing();
  return check_status();
}
