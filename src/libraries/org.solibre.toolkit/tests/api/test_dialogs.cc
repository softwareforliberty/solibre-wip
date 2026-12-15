// Covers: spreadsheet R51
//
// The toolkit's dialogs through the public API, over a fake worker: a window
// of 420 by 160 that can't be resized, the text and the buttons in it, Enter
// pressing the default button, Escape, the close button and Super+W
// answering with the cancel button, an answer closing the dialog then
// calling its handler, the owner closing it unanswered, and the rules a show
// must keep.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/dialog.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, keysyms and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::MessageDialog;
using solibre::toolkit::PromptDialog;
using solibre::toolkit::Size;
using solibre::toolkit::Window;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;
const std::vector<std::string> kThree{"Don't Save", "Cancel", "Save"};

// The nodes of the buttons the worker was sent, in the order they were made.
std::vector<std::uint32_t> ButtonNodes(Harness &harness) {
  std::vector<std::uint32_t> nodes;
  for (const auto &set : SentOf<app::SetButton>(harness.Platform())) {
    nodes.push_back(set.node);
  }
  return nodes;
}

app::Region Click(std::uint32_t node) {
  return app::Region{1, node, app::RegionKind::kClicked, 1};
}

app::Key Press(std::uint32_t keysym) {
  return app::Key{1, keysym, "", true, false};
}

// A prompt of the three buttons, cancel being the second, which records its
// answers.
struct Asked {
  PromptDialog *dialog = nullptr;
  std::vector<std::size_t> answers;
};

Asked Ask(Harness &harness, Window *owner = nullptr,
          std::optional<std::size_t> cancel = 1) {
  Asked asked;
  auto shown = PromptDialog::Show(harness.App(), owner, "Spreadsheet",
                                  "Save changes to “a.csv”?", kThree, cancel);
  Expect(shown.has_value());
  if (shown) {
    asked.dialog = &shown->get();
    asked.dialog->OnAnswered([&answers = asked.answers](std::size_t index) {
      answers.push_back(index);
    });
  }
  return asked;
}

void TestAPromptIsAWindowOf420By160ThatCannotBeResized() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run() == 1);

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 1);
  Expect(created.at(0).title == "Spreadsheet");
  Expect(created.at(0).width == 420 && created.at(0).height == 160);
  Expect(!created.at(0).resizable);
  Expect(asked.answers.empty());
}

void TestAPromptHoldsItsTextAndItsButtonsInOrder() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run() == 1);

  Expect(ButtonNodes(harness).size() == 3);
  std::vector<std::string> labels;
  for (const auto &set : SentOf<app::SetButton>(harness.Platform())) {
    labels.push_back(set.item.label);
  }
  Expect(labels == kThree);
  bool text = false;
  for (const auto &set : SentOf<app::SetText>(harness.Platform())) {
    text = text || set.text == "Save changes to “a.csv”?";
  }
  Expect(text);
}

// The buttons' nodes: the card column is node 1, its text 2, its row 3, and
// each button a node and its text.
constexpr std::uint32_t kFirst = 4;
constexpr std::uint32_t kSecond = 6;
constexpr std::uint32_t kThird = 8;

void TestTheButtonsAreTheNodesTheTestsClick() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run() == 1);

  Expect(ButtonNodes(harness) ==
         (std::vector<std::uint32_t>{kFirst, kSecond, kThird}));
}

void TestAClickAnswersWithItsButtonThenClosesTheDialog() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run({Messages(Click(kThird))}) == 1);

  Expect(asked.answers == (std::vector<std::size_t>{2}));
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestEnterPressesTheDefaultButtonTheLast() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run({Messages(Press(kReturn))}) == 1);

  Expect(asked.answers == (std::vector<std::size_t>{2}));
}

// Runs `message` as the user's input, and expects the cancel button, the
// second, to have answered and the dialog's window to have gone.
template <typename Input>
void ExpectCancelBy(Harness &harness, const Asked &asked, Input input) {
  Expect(harness.Run({Messages(std::move(input))}) == 1);
  Expect(asked.answers == (std::vector<std::size_t>{1}));
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestEscapeAnswersWithTheCancelButton() {
  Harness harness;
  const Asked asked = Ask(harness);

  ExpectCancelBy(harness, asked, Press(kEscape));
}

void TestTheCloseButtonAndSuperWAnswerWithTheCancelButton() {
  Harness harness;
  const Asked asked = Ask(harness);

  // The desktop sends both as `close`.
  ExpectCancelBy(harness, asked, app::Close{1});
}

void TestWithNoCancelEscapeAndTheCloseButtonDoNothing() {
  Harness harness;
  const Asked asked = Ask(harness, nullptr, std::nullopt);

  Expect(harness.Run({Messages(Press(kEscape)), Messages(app::Close{1})}) == 1);

  Expect(asked.answers.empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

void TestADialogAnswersOnce() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run({Messages(Click(kFirst), Click(kThird))}) == 1);

  Expect(asked.answers == (std::vector<std::size_t>{0}));
}

void TestTheHandlerIsNotCalledInTheTurnOfShow() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(asked.answers.empty());
  Expect(harness.Run({Messages(Click(kFirst))}) == 1);
  Expect(asked.answers == (std::vector<std::size_t>{0}));
}

void TestTheOwnersCloseButtonClosesTheDialogUnanswered() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  const Asked asked = Ask(harness, &owner);
  const std::uint32_t owner_window = 1;
  (void)owner_window;

  // The owner is window 1 and the dialog window 2.
  Expect(harness.Run({Messages(app::Close{1}), Messages(), Messages()}) == 1);

  Expect(asked.answers.empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 2);
}

// Runs the turns of a close made from a focus handler, and expects no answer
// and `destroyed` windows gone. The calls that close are made in the second
// turn, once the first has made the windows on the worker: a window closed
// before that is never made.
void ExpectUnansweredAfterFocus(Harness &harness, const Asked &asked,
                                std::size_t destroyed) {
  Expect(harness.Run({Messages(), Messages(app::Focus{1, true}), Messages()}) ==
         1);
  Expect(asked.answers.empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == destroyed);
}

void TestTheOwnersCloseCallClosesTheDialogUnanswered() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  const Asked asked = Ask(harness, &owner);
  owner.OnFocused([&owner](bool /*focused*/) { owner.Close(); });

  ExpectUnansweredAfterFocus(harness, asked, 2);
}

void TestCloseClosesTheDialogUnanswered() {
  Harness harness;
  Window &other = harness.MakeWindow();
  const Asked asked = Ask(harness);
  other.OnFocused([&asked](bool /*focused*/) { asked.dialog->Close(); });

  ExpectUnansweredAfterFocus(harness, asked, 1);
}

void TestRaiseAsksTheDisplayToRaiseTheDialogsWindow() {
  Harness harness;
  const Asked asked = Ask(harness);
  asked.dialog->Raise();

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::RaiseWindow>() == 1);
}

void TestAMessageIsOneButtonOkByDefaultAndEveryWayOutDismissesIt() {
  for (int way = 0; way < 4; ++way) {
    Harness harness;
    auto shown =
        MessageDialog::Show(harness.App(), nullptr, "Spreadsheet", "Not text.");
    Expect(shown.has_value());
    int dismissed = 0;
    shown->get().OnDismissed([&dismissed] { ++dismissed; });
    const std::vector<solibre::toolkit::testing::Batch> ways{
        Messages(Click(4)), Messages(Press(kReturn)), Messages(Press(kEscape)),
        Messages(app::Close{1})};

    Expect(harness.Run({ways.at(static_cast<std::size_t>(way))}) == 1);

    Expect(dismissed == 1);
    Expect(SentOf<app::SetButton>(harness.Platform()).at(0).item.label == "OK");
  }
}

void TestAMessageTakesAnotherButtonText() {
  Harness harness;
  auto shown =
      MessageDialog::Show(harness.App(), nullptr, "T", "Text", "Got it");
  Expect(shown.has_value());

  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetButton>(harness.Platform()).at(0).item.label ==
         "Got it");
}

void TestAShowThatBreaksARuleGivesItsErrorAndShowsNothing() {
  Harness harness;
  const std::string too_long(65, 'a');
  const std::vector<std::vector<std::string>> bad{
      {}, {"a", "b", "c", "d"}, {""}, {too_long}};
  for (const auto &buttons : bad) {
    Expect(Is(PromptDialog::Show(harness.App(), nullptr, "T", "x", buttons,
                                 std::nullopt),
              Error::kOutOfRange));
  }
  Expect(Is(PromptDialog::Show(harness.App(), nullptr, "T", "x", {"a", "b"}, 2),
            Error::kOutOfRange));
  Expect(Is(MessageDialog::Show(harness.App(), nullptr, "T", "x", ""),
            Error::kOutOfRange));
  Expect(Is(MessageDialog::Show(harness.App(), nullptr, "T", "x", too_long),
            Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 0);
}

void TestAShowBeforeConnectIsNotConnected() {
  solibre::toolkit::Application application;

  Expect(Is(
      PromptDialog::Show(application, nullptr, "T", "x", {"a"}, std::nullopt),
      Error::kNotConnected));
  Expect(Is(MessageDialog::Show(application, nullptr, "T", "x"),
            Error::kNotConnected));
}

void TestTheDisplaysRefusalShowsNothingAndCallsNoHandler() {
  Harness harness;
  for (int each = 0; each < 256; ++each) {
    (void)harness.MakeWindow(Size{64, 64}, Size{64, 64});
  }

  const auto shown =
      PromptDialog::Show(harness.App(), nullptr, "T", "x", {"a"}, std::nullopt);

  Expect(Is(shown, Error::kTooManyWindows));
  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::CreateWindow>() == 256);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPromptIsAWindowOf420By160ThatCannotBeResized();
  TestAPromptHoldsItsTextAndItsButtonsInOrder();
  TestTheButtonsAreTheNodesTheTestsClick();
  TestAClickAnswersWithItsButtonThenClosesTheDialog();
  TestEnterPressesTheDefaultButtonTheLast();
  TestEscapeAnswersWithTheCancelButton();
  TestTheCloseButtonAndSuperWAnswerWithTheCancelButton();
  TestWithNoCancelEscapeAndTheCloseButtonDoNothing();
  TestADialogAnswersOnce();
  TestTheHandlerIsNotCalledInTheTurnOfShow();
  TestTheOwnersCloseButtonClosesTheDialogUnanswered();
  TestTheOwnersCloseCallClosesTheDialogUnanswered();
  TestCloseClosesTheDialogUnanswered();
  TestRaiseAsksTheDisplayToRaiseTheDialogsWindow();
  TestAMessageIsOneButtonOkByDefaultAndEveryWayOutDismissesIt();
  TestAMessageTakesAnotherButtonText();
  TestAShowThatBreaksARuleGivesItsErrorAndShowsNothing();
  TestAShowBeforeConnectIsNotConnected();
  TestTheDisplaysRefusalShowsNothingAndCallsNoHandler();
  return check_status();
}
