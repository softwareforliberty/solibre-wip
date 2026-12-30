// Covers: spreadsheet R51; toolkit-parts R12, R38, R39, R40
//
// The toolkit's dialogs through the public API, over a fake worker: a window
// of 420 by 160 that can't be resized, the text and the buttons in it, each
// button's role, Enter pressing the default button, Escape, the close button
// and Super+W pressing the cancel one or answering none, an answer closing
// the dialog then calling its handler once, the owner sent and closing it, and
// the rules a show must keep.
#include <cstddef>
#include <cstdint>
#include <functional>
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
using solibre::toolkit::ButtonRole;
using solibre::toolkit::DialogButton;
using solibre::toolkit::Error;
using solibre::toolkit::MessageDialog;
using solibre::toolkit::PromptDialog;
using solibre::toolkit::Size;
using solibre::toolkit::Window;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

using Prompt = PromptDialog<int>;
using Buttons = std::vector<DialogButton<int>>;

constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;

// Don't Save (plain, 0), Cancel (cancel, none) and Save (default, 2).
Buttons Three() {
  return {
      {.title = "Don't Save", .role = ButtonRole::kPlain, .value = 0},
      {.title = "Cancel", .role = ButtonRole::kCancel, .value = std::nullopt},
      {.title = "Save", .role = ButtonRole::kDefault, .value = 2}};
}

// The nodes of the buttons the worker was sent, in the order they were made.
std::vector<std::uint32_t> ButtonNodes(Harness &harness) {
  std::vector<std::uint32_t> nodes;
  for (const auto &set : SentOf<app::SetButton>(harness.Platform())) {
    nodes.push_back(set.node);
  }
  return nodes;
}

app::Region Click(std::uint32_t node, std::uint32_t window = 1) {
  return app::Region{.window = window,
                     .region = node,
                     .kind = app::RegionKind::kClicked,
                     .count = 1};
}

app::Key Press(std::uint32_t keysym, std::uint32_t window = 1) {
  return app::Key{.window = window,
                  .keysym = keysym,
                  .text = "",
                  .pressed = true,
                  .repeat = false};
}

// A prompt of the three buttons, which records its answers: each is the
// value the app was given, or none.
struct Asked {
  Prompt *dialog = nullptr;
  std::shared_ptr<std::vector<std::optional<int>>> answers =
      std::make_shared<std::vector<std::optional<int>>>();
};

Asked Ask(Harness &harness, Buttons buttons = Three(),
          std::optional<std::reference_wrapper<Window>> owner = std::nullopt) {
  Asked asked;
  auto shown = Prompt::Show(harness.App(), owner, "Spreadsheet",
                            "Save changes to “a.csv”?", std::move(buttons));
  Expect(shown.has_value());
  if (shown) {
    asked.dialog = &shown->get();
    asked.dialog->OnAnswer([answers = asked.answers](std::optional<int> value) {
      answers->push_back(value);
    });
  }
  return asked;
}

// Shows a prompt owned by `owner`, a window of an earlier turn, in the third
// turn of a run, and gives where it will be written.
void AskOwnedLater(Harness &harness, Window &owner, Asked &asked) {
  harness.App().Post([&harness, &owner, &asked] {
    harness.App().Post([&harness, &owner, &asked] {
      asked = Ask(harness, Three(), std::ref(owner));
    });
  });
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
  Expect(asked.answers->empty());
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
  Expect(labels == (std::vector<std::string>{"Don't Save", "Cancel", "Save"}));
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

void TestAClickAnswersWithItsButtonsValueThenClosesTheDialog() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run({Messages(Click(kThird))}) == 1);

  Expect(*asked.answers == (std::vector<std::optional<int>>{2}));
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestTheCancelButtonAnswersNone() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run({Messages(Click(kSecond))}) == 1);

  Expect(*asked.answers == (std::vector<std::optional<int>>{std::nullopt}));
}

void TestEnterPressesTheDefaultButtonWhicheverPlaceItHas() {
  Harness harness;
  const Asked asked = Ask(
      harness, {{.title = "Save", .role = ButtonRole::kDefault, .value = 7},
                {.title = "Cancel", .role = ButtonRole::kCancel, .value = {}}});

  Expect(harness.Run({Messages(Press(kReturn))}) == 1);

  Expect(*asked.answers == (std::vector<std::optional<int>>{7}));
}

void TestWithNoDefaultEnterDoesNothing() {
  Harness harness;
  const Asked asked = Ask(
      harness, {{.title = "Don't Save", .role = ButtonRole::kPlain, .value = 0},
                {.title = "Cancel", .role = ButtonRole::kCancel, .value = {}}});

  Expect(harness.Run({Messages(Press(kReturn))}) == 1);

  Expect(asked.answers->empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

// Runs `input` from the user, and expects none to have been answered and the
// dialog's window to have gone.
template <typename Input>
void ExpectNoneBy(Harness &harness, const Asked &asked, Input input) {
  Expect(harness.Run({Messages(std::move(input))}) == 1);
  Expect(*asked.answers == (std::vector<std::optional<int>>{std::nullopt}));
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestEscapeAnswersWithTheCancelButtonsNone() {
  Harness harness;
  const Asked asked = Ask(harness);

  ExpectNoneBy(harness, asked, Press(kEscape));
}

void TestTheCloseButtonAndSuperWAnswerWithTheCancelButtonsNone() {
  Harness harness;
  const Asked asked = Ask(harness);

  // The desktop sends both as `close`.
  ExpectNoneBy(harness, asked, app::Close{1});
}

void TestWithNoCancelEscapeAndTheCloseButtonAnswerNone() {
  for (int way = 0; way < 2; ++way) {
    Harness harness;
    const Asked asked = Ask(
        harness, {{.title = "No", .role = ButtonRole::kPlain, .value = 0},
                  {.title = "Yes", .role = ButtonRole::kDefault, .value = 1}});

    if (way == 0) {
      ExpectNoneBy(harness, asked, Press(kEscape));
    } else {
      ExpectNoneBy(harness, asked, app::Close{1});
    }
  }
}

void TestADestructiveButtonIsFilledInTheDestructiveRole() {
  Harness harness;
  const Asked asked = Ask(
      harness,
      {{.title = "Cancel", .role = ButtonRole::kCancel, .value = {}},
       {.title = "Empty Trash", .role = ButtonRole::kDestructive, .value = 1}});

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetButton>(harness.Platform(), 4).container.fill ==
         "button.fill");
  Expect(LastFor<app::SetButton>(harness.Platform(), 6).container.fill ==
         "button.destructive.fill");
}

void TestADialogAnswersOnce() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(harness.Run({Messages(Click(kFirst), Click(kThird))}) == 1);

  Expect(*asked.answers == (std::vector<std::optional<int>>{0}));
}

void TestTheHandlerIsNotCalledInTheTurnOfShow() {
  Harness harness;
  const Asked asked = Ask(harness);

  Expect(asked.answers->empty());
  Expect(harness.Run({Messages(Click(kFirst))}) == 1);
  Expect(*asked.answers == (std::vector<std::optional<int>>{0}));
}

void TestTheOwnerIsSentWithTheDialogsWindow() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  Asked asked;
  AskOwnedLater(harness, owner, asked);

  Expect(harness.Run({Messages(), Messages(), Messages()}) == 1);

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 2);
  Expect(created.at(0).owner == -1);
  Expect(created.at(1).owner == 1);
}

void TestTheOwnersCloseButtonAnswersNone() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  Asked asked;
  AskOwnedLater(harness, owner, asked);

  Expect(harness.Run({Messages(), Messages(), Messages(app::Close{1}),
                      Messages(), Messages()}) == 1);

  Expect(*asked.answers == (std::vector<std::optional<int>>{std::nullopt}));
  Expect(harness.Platform().Count<app::DestroyWindow>() == 2);
}

// jscpd:ignore-start (two scripts of one shape: the owner closes, by the
// display and by a call)
void TestTheOwnersCloseCallAnswersNone() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  Asked asked;
  AskOwnedLater(harness, owner, asked);
  owner.OnFocused([&owner](bool /*focused*/) { owner.Close(); });

  Expect(harness.Run({Messages(), Messages(), Messages(),
                      Messages(app::Focus{.window = 1, .focused = true}),
                      Messages()}) == 1);

  Expect(*asked.answers == (std::vector<std::optional<int>>{std::nullopt}));
  Expect(harness.Platform().Count<app::DestroyWindow>() == 2);
}

// jscpd:ignore-end
void TestAnOwnerThatIsNotShownYetIsRefused() {
  Harness harness;
  Window &owner = harness.MakeWindow();

  Expect(Is(Prompt::Show(harness.App(), std::ref(owner), "T", "x", Three()),
            Error::kOutOfRange));
  Expect(Is(MessageDialog::Show(harness.App(), std::ref(owner), "T", "x"),
            Error::kOutOfRange));
  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 1);
}

// Runs the app, whose other window closes the dialog when it is focused, and
// gives the dialog's handle from before it closed.
Asked RunClosingTheDialog(Harness &harness,
                          solibre::toolkit::DialogHandle &handle) {
  Window &other = harness.MakeWindow();
  const Asked asked = Ask(harness);
  handle = asked.dialog->Handle();
  other.OnFocused([&asked](bool /*focused*/) { asked.dialog->Close(); });

  Expect(harness.Run({Messages(),
                      Messages(app::Focus{.window = 1, .focused = true}),
                      Messages()}) == 1);
  return asked;
}

void TestCloseClosesTheDialogCallingNoHandler() {
  Harness harness;
  solibre::toolkit::DialogHandle handle;
  const Asked asked = RunClosingTheDialog(harness, handle);

  Expect(asked.answers->empty());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestRaiseAsksTheDisplayToRaiseTheDialogsWindow() {
  Harness harness;
  const Asked asked = Ask(harness);
  asked.dialog->Raise();

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::RaiseWindow>() == 1);
}

void TestAHandleRaisesTheDialogWhileItIsOpen() {
  Harness harness;
  const Asked asked = Ask(harness);
  const auto handle = asked.dialog->Handle();

  Expect(handle.IsOpen());
  Expect(handle.Raise());
  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::RaiseWindow>() == 1);
}

void TestAHandleToAClosedDialogDoesNothing() {
  Harness harness;
  solibre::toolkit::DialogHandle handle;
  RunClosingTheDialog(harness, handle);

  Expect(!handle.IsOpen());
  Expect(!handle.Raise());
  handle.Close();
  Expect(harness.Platform().Count<app::RaiseWindow>() == 0);
}

void TestAHandleToAnAnsweredDialogDoesNothing() {
  Harness harness;
  const Asked asked = Ask(harness);
  const auto handle = asked.dialog->Handle();
  Expect(harness.Run({Messages(), Messages(app::Key{.window = 1,
                                                    .keysym = kEscape,
                                                    .text = "",
                                                    .pressed = true,
                                                    .repeat = false})}) == 1);

  Expect(!handle.Raise());
  Expect(harness.Platform().Count<app::RaiseWindow>() == 0);
}

void TestADefaultHandleNamesNoDialog() {
  const solibre::toolkit::DialogHandle handle;

  Expect(!handle.IsOpen());
  Expect(!handle.Raise());
}

void TestAMessageIsOneButtonOkByDefaultAndEveryWayOutDismissesIt() {
  for (int way = 0; way < 4; ++way) {
    Harness harness;
    auto shown = MessageDialog::Show(harness.App(), std::nullopt, "Spreadsheet",
                                     "Not text.");
    Expect(shown.has_value());
    int dismissed = 0;
    shown->get().OnDismissed([&dismissed] { ++dismissed; });
    const std::vector<Batch> ways{Messages(Click(4)), Messages(Press(kReturn)),
                                  Messages(Press(kEscape)),
                                  Messages(app::Close{1})};

    Expect(harness.Run({ways.at(static_cast<std::size_t>(way))}) == 1);

    Expect(dismissed == 1);
    Expect(SentOf<app::SetButton>(harness.Platform()).at(0).item.label == "OK");
  }
}

void TestAMessageTheOwnerClosesIsDismissedAndCloseCallsNoHandler() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  int dismissed = 0;
  harness.App().Post([&] {
    harness.App().Post([&] {
      auto shown =
          MessageDialog::Show(harness.App(), std::ref(owner), "T", "x");
      Expect(shown.has_value());
      shown->get().OnDismissed([&dismissed] { ++dismissed; });
    });
  });

  Expect(harness.Run({Messages(), Messages(), Messages(app::Close{1}),
                      Messages(), Messages()}) == 1);

  Expect(dismissed == 1);

  Harness other;
  auto closed = MessageDialog::Show(other.App(), std::nullopt, "T", "x");
  Expect(closed.has_value());
  int heard = 0;
  closed->get().OnDismissed([&heard] { ++heard; });
  closed->get().Close();
  Expect(other.Run() == 1);
  Expect(heard == 0);
}

void TestAMessageTakesAnotherButtonText() {
  Harness harness;
  const auto shown =
      MessageDialog::Show(harness.App(), std::nullopt, "T", "Text", "Got it");
  Expect(shown.has_value());

  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetButton>(harness.Platform()).at(0).item.label ==
         "Got it");
}

void TestAShowThatBreaksARuleGivesItsErrorAndShowsNothing() {
  Harness harness;
  const std::string too_long(65, 'a');
  const auto plain = [](std::string title) {
    return DialogButton<int>{
        .title = std::move(title), .role = ButtonRole::kPlain, .value = 1};
  };
  const std::vector<Buttons> bad{
      {},
      {plain("a"), plain("b"), plain("c"), plain("d")},
      {plain("")},
      {plain(too_long)},
      // A cancel button with a value, and another without one.
      {{.title = "a", .role = ButtonRole::kCancel, .value = 1}},
      {{.title = "a", .role = ButtonRole::kPlain, .value = std::nullopt}},
      // Two cancel buttons, two default buttons.
      {{.title = "a", .role = ButtonRole::kCancel, .value = {}},
       {.title = "b", .role = ButtonRole::kCancel, .value = {}}},
      {{.title = "a", .role = ButtonRole::kDefault, .value = 1},
       {.title = "b", .role = ButtonRole::kDefault, .value = 2}}};
  for (const Buttons &buttons : bad) {
    Expect(Is(Prompt::Show(harness.App(), std::nullopt, "T", "x", buttons),
              Error::kOutOfRange));
  }
  Expect(Is(MessageDialog::Show(harness.App(), std::nullopt, "T", "x", ""),
            Error::kOutOfRange));
  Expect(
      Is(MessageDialog::Show(harness.App(), std::nullopt, "T", "x", too_long),
         Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 0);
}

void TestAShowBeforeConnectIsNotConnected() {
  solibre::toolkit::Application application;

  Expect(
      Is(Prompt::Show(application, std::nullopt, "T", "x",
                      {{.title = "a", .role = ButtonRole::kPlain, .value = 1}}),
         Error::kNotConnected));
  Expect(Is(MessageDialog::Show(application, std::nullopt, "T", "x"),
            Error::kNotConnected));
}

void TestTheDisplaysRefusalShowsNothingAndCallsNoHandler() {
  Harness harness;
  for (int each = 0; each < 256; ++each) {
    (void)harness.MakeWindow(Size{.width = 64, .height = 64},
                             Size{.width = 64, .height = 64});
  }

  const auto shown =
      Prompt::Show(harness.App(), std::nullopt, "T", "x",
                   {{.title = "a", .role = ButtonRole::kPlain, .value = 1}});

  Expect(Is(shown, Error::kTooManyWindows));
  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::CreateWindow>() == 256);
}

// A connection that ends leaves its windows to the application's destructor,
// which frees the owner of a dialog before the dialog (the map's order); the
// owner's closing answers the dialog none, which posts to an application that
// is half gone, and that must end quietly.
void TestAnApplicationThatEndsWithADialogOpenGoesQuietly() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  (void)harness.MakeWindow();
  Asked asked;
  AskOwnedLater(harness, owner, asked);

  Expect(harness.Run() == 1);

  Expect(asked.dialog != nullptr);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPromptIsAWindowOf420By160ThatCannotBeResized();
  TestAPromptHoldsItsTextAndItsButtonsInOrder();
  TestTheButtonsAreTheNodesTheTestsClick();
  TestAClickAnswersWithItsButtonsValueThenClosesTheDialog();
  TestTheCancelButtonAnswersNone();
  TestEnterPressesTheDefaultButtonWhicheverPlaceItHas();
  TestWithNoDefaultEnterDoesNothing();
  TestEscapeAnswersWithTheCancelButtonsNone();
  TestTheCloseButtonAndSuperWAnswerWithTheCancelButtonsNone();
  TestWithNoCancelEscapeAndTheCloseButtonAnswerNone();
  TestADestructiveButtonIsFilledInTheDestructiveRole();
  TestADialogAnswersOnce();
  TestTheHandlerIsNotCalledInTheTurnOfShow();
  TestTheOwnerIsSentWithTheDialogsWindow();
  TestTheOwnersCloseButtonAnswersNone();
  TestTheOwnersCloseCallAnswersNone();
  TestAnOwnerThatIsNotShownYetIsRefused();
  TestCloseClosesTheDialogCallingNoHandler();
  TestRaiseAsksTheDisplayToRaiseTheDialogsWindow();
  TestAHandleRaisesTheDialogWhileItIsOpen();
  TestAHandleToAClosedDialogDoesNothing();
  TestAHandleToAnAnsweredDialogDoesNothing();
  TestADefaultHandleNamesNoDialog();
  TestAMessageIsOneButtonOkByDefaultAndEveryWayOutDismissesIt();
  TestAMessageTheOwnerClosesIsDismissedAndCloseCallsNoHandler();
  TestAMessageTakesAnotherButtonText();
  TestAShowThatBreaksARuleGivesItsErrorAndShowsNothing();
  TestAShowBeforeConnectIsNotConnected();
  TestTheDisplaysRefusalShowsNothingAndCallsNoHandler();
  TestAnApplicationThatEndsWithADialogOpenGoesQuietly();
  return check_status();
}
