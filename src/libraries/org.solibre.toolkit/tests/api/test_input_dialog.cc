// Covers: basic-widgets R2, R30, R33, R34
//
// `InputDialog` through the public API, over a fake worker: its window, text,
// field and buttons, what answers it with what, and what it refuses.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/input_dialog.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, keysyms and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::InputDialog;
using solibre::toolkit::InputDialogOptions;
using solibre::toolkit::Window;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::ChildrenOf;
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

void TestAWordOrTitleOutsideItsLimitsIsRefusedShowingNothing() {
  Harness harness;
  const std::string too_long(65, 'w');
  const std::vector<InputDialogOptions> bad{
      {.ok = ""}, {.ok = too_long}, {.cancel = ""}, {.cancel = too_long}};
  for (const InputDialogOptions &options : bad) {
    Expect(Is(InputDialog::Show(harness.App(), std::nullopt, "T", "x", options),
              Error::kOutOfRange));
  }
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

// Shows an input dialog whose answers `answers` takes, and gives the dialog.
InputDialog &Ask(Harness &harness, Answers &answers) {
  const auto shown = InputDialog::Show(harness.App(), std::nullopt, "T", "x");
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
          {[] {},
           [&] {
             const auto shown =
                 InputDialog::Show(harness.App(), std::ref(owner), "T", "x");
             Expect(shown.has_value());
             shown->get().OnAnswer(
                 [&answers](const std::optional<std::string> &answer) {
                   answers.push_back(answer);
                 });
           },
           [] {}, [] {}},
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
  return check_status();
}
