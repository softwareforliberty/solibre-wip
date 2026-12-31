// Covers: basic-widgets R30, R32, R33, R35, R36, R37, R38, R39, R40
//
// The frame every dialog is made in, through a small dialog of the test's own,
// over a fake worker: the content between the text and the buttons, the
// window's height and close button, no button at all, a text and a button the
// dialog changes while it is open, content the window refuses, the hooks for a
// press and a way out, and closing once.
// jscpd:ignore-start (each test names the headers it uses)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
// jscpd:ignore-end

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "api/dialog_frame.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/dialog.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/window.h"

// The numbers are node ids, keysyms and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Box;
using solibre::toolkit::ButtonRole;
using solibre::toolkit::Column;
using solibre::toolkit::Dialog;
using solibre::toolkit::Error;
using solibre::toolkit::Ignore;
using solibre::toolkit::Label;
using solibre::toolkit::Window;
using solibre::toolkit::detail::DialogFrame;
using solibre::toolkit::detail::DialogShape;
using solibre::toolkit::detail::WayOut;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;

// A dialog with nothing of its own: what the frame makes of a shape.
class Framed final : public Dialog {
 public:
  explicit Framed(Application &application) : Dialog(application) {}
  using Dialog::SetAnswerHandler;
};

app::Key Press(std::uint32_t keysym) {
  return app::Key{.window = 1,
                  .keysym = keysym,
                  .text = "",
                  .pressed = true,
                  .repeat = false};
}

// The node of the second of two buttons, when there is no content.
constexpr std::uint32_t kSecondButton = 6;

app::Region Click(std::uint32_t node) {
  return app::Region{.window = 1,
                     .region = node,
                     .kind = app::RegionKind::kClicked,
                     .count = 1};
}

// Records each press `dialog`'s button hook hears.
std::shared_ptr<std::vector<std::size_t>> PressesOf(Framed &dialog) {
  auto pressed = std::make_shared<std::vector<std::size_t>>();
  DialogFrame::State(dialog).on_button_ = [pressed](std::size_t index) {
    pressed->push_back(index);
  };
  return pressed;
}

// Records each way out `dialog`'s hook hears.
std::shared_ptr<std::vector<WayOut>> WaysOutOf(Framed &dialog) {
  auto ways = std::make_shared<std::vector<WayOut>>();
  DialogFrame::State(dialog).on_way_out_ = [ways](WayOut way) {
    ways->push_back(way);
  };
  return ways;
}

// Records each answer of `dialog`.
std::shared_ptr<std::vector<std::optional<std::size_t>>> AnswersOf(
    Framed &dialog) {
  auto answers = std::make_shared<std::vector<std::optional<std::size_t>>>();
  dialog.SetAnswerHandler([answers](std::optional<std::size_t> index) {
    answers->push_back(index);
  });
  return answers;
}

// A framed dialog and what opening it gave.
struct Opened {
  std::shared_ptr<Framed> dialog;
  std::expected<void, Error> result;
};

Opened Open(
    Harness &harness, DialogShape shape,
    std::optional<std::reference_wrapper<Window>> owner = std::nullopt) {
  auto dialog = std::make_shared<Framed>(harness.App());
  const auto result = DialogFrame::Open(harness.App(), dialog, owner, "Title",
                                        "The text", std::move(shape));
  return {.dialog = std::move(dialog), .result = result};
}

// The shape of a prompt with one button, OK.
DialogShape OneButton() {
  return {.buttons = {{.title = "OK", .role = ButtonRole::kDefault}}};
}

// The shape of a prompt with Cancel, then OK.
DialogShape TwoButtons() {
  return {.buttons = {{.title = "Cancel", .role = ButtonRole::kCancel},
                      {.title = "OK", .role = ButtonRole::kDefault}}};
}

// Whether the button titled `title` was last sent enabled.
bool ButtonEnabled(Harness &harness, const std::string &title) {
  bool enabled = false;
  for (const auto &set : SentOf<app::SetButton>(harness.Platform())) {
    if (set.item.label == title) {
      enabled = set.item.enabled;
    }
  }
  return enabled;
}

// The nodes added under `parent`, in order.
std::vector<std::uint32_t> ChildrenOf(Harness &harness, std::uint32_t parent) {
  std::vector<std::uint32_t> children;
  for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
    if (add.parent == parent) {
      children.push_back(add.node);
    }
  }
  return children;
}

// The node whose text is `text`, or 0.
std::uint32_t NodeWithText(Harness &harness, const std::string &text) {
  for (const auto &set : SentOf<app::SetText>(harness.Platform())) {
    if (set.text == text) {
      return set.node;
    }
  }
  return 0;
}

void TestTheContentGoesBetweenTheTextAndTheButtons() {
  Harness harness;
  DialogShape shape = OneButton();
  shape.content = std::make_unique<Label>("Inside");
  const Opened opened = Open(harness, std::move(shape));
  Expect(opened.result.has_value());

  Expect(harness.Run() == 1);

  const auto children = ChildrenOf(harness, 1);
  Expect(children.size() == 3);
  Expect(children.size() == 3 &&
         children[0] == NodeWithText(harness, "The text"));
  Expect(children.size() == 3 &&
         children[1] == NodeWithText(harness, "Inside"));
}

// The window the worker is sent for a dialog of `shape`.
auto WindowFor(DialogShape shape) {
  Harness harness;
  const Opened opened = Open(harness, std::move(shape));
  Expect(opened.result.has_value());
  Expect(harness.Run() == 1);
  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 1);
  return created.at(0);
}

void TestAShapeWithNoCloseButtonMakesAWindowWithoutOne() {
  DialogShape shape = OneButton();
  shape.close_button = false;

  Expect(WindowFor(std::move(shape)).buttons == 0);
}

void TestAShapeIsTheWindowsHeight() {
  DialogShape shape = OneButton();
  shape.height = 208;

  const auto window = WindowFor(std::move(shape));

  Expect(window.width == 420);
  Expect(window.height == 208 && window.min_height == 208);
}

void TestAShapeThatAllowsNoButtonHasNoRowOfThem() {
  Harness harness;
  const Opened opened = Open(harness, {.may_be_buttonless = true});
  Expect(opened.result.has_value());

  Expect(harness.Run() == 1);

  Expect(ChildrenOf(harness, 1) ==
         std::vector<std::uint32_t>{NodeWithText(harness, "The text")});
}

void TestANewTextReplacesTheDialogsText() {
  Harness harness;
  const Opened opened = Open(harness, OneButton());

  Expect(DialogFrame::State(*opened.dialog).SetText("New").has_value());

  Expect(harness.Run() == 1);

  Expect(NodeWithText(harness, "New") != 0);
  Expect(NodeWithText(harness, "The text") == 0);
}

void TestARefusedTextGivesTheLabelsErrorAndKeepsTheOld() {
  Harness harness;
  const Opened opened = Open(harness, OneButton());

  Expect(Is(DialogFrame::State(*opened.dialog).SetText(std::string(4097, 'a')),
            Error::kTextTooLong));

  Expect(harness.Run() == 1);

  Expect(NodeWithText(harness, "The text") != 0);
}

void TestAButtonIsDisabledByItsPlaceInTheRow() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());

  DialogFrame::State(*opened.dialog).EnableButton(1, false);

  Expect(harness.Run() == 1);

  Expect(ButtonEnabled(harness, "Cancel"));
  Expect(!ButtonEnabled(harness, "OK"));
}

void TestEnterPressesNothingWhileTheDefaultButtonIsDisabled() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());
  const auto answers = AnswersOf(*opened.dialog);

  DialogFrame::State(*opened.dialog).EnableButton(1, false);

  Expect(harness.Run({Messages(Press(kReturn))}) == 1);

  Expect(answers->empty());
  Expect(opened.dialog->Handle().IsOpen());
}

void TestContentTheWindowRefusesShowsNothing() {
  Harness harness;
  auto full = std::make_unique<Column>();
  for (int each = 0; each < 5000; ++each) {
    Ignore(full->Add(std::make_unique<Box>()));
  }
  DialogShape shape = OneButton();
  shape.content = std::move(full);
  const Opened opened = Open(harness, std::move(shape));

  Expect(!opened.result.has_value());
  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::CreateWindow>() == 0);
}

void TestAButtonsPressGoesToItsHookAndNotToTheAnswer() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());
  const auto answers = AnswersOf(*opened.dialog);
  const auto pressed = PressesOf(*opened.dialog);

  Expect(harness.Run({Messages(Click(kSecondButton))}) == 1);

  Expect(*pressed == std::vector<std::size_t>{1});
  Expect(answers->empty());
  Expect(opened.dialog->Handle().IsOpen());
}

void TestEnterPressesTheDefaultButtonThroughItsHook() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());
  const auto pressed = PressesOf(*opened.dialog);

  Expect(harness.Run({Messages(Press(kReturn))}) == 1);

  Expect(*pressed == std::vector<std::size_t>{1});
}

void TestEscapeGoesToTheWayOutHookAsEscape() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());
  const auto answers = AnswersOf(*opened.dialog);
  const auto ways = WaysOutOf(*opened.dialog);

  Expect(harness.Run({Messages(Press(kEscape))}) == 1);

  Expect(*ways == std::vector<WayOut>{WayOut::kEscape});
  Expect(answers->empty());
  Expect(opened.dialog->Handle().IsOpen());
}

void TestTheCloseButtonGoesToTheWayOutHookAsItsOwn() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());
  const auto ways = WaysOutOf(*opened.dialog);

  Expect(harness.Run({Messages(app::Close{1})}) == 1);

  Expect(*ways == std::vector<WayOut>{WayOut::kCloseButton});
  Expect(opened.dialog->Handle().IsOpen());
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

// A dialog owned by a window of an earlier turn, which hears its ways out.
struct Owned {
  Opened opened;
  std::shared_ptr<std::vector<WayOut>> ways;
};

// Opens `owned` in the third turn of the run, owned by `owner`.
void OpenOwnedLater(Harness &harness, Window &owner, Owned &owned) {
  harness.App().Post([&harness, &owner, &owned] {
    harness.App().Post([&harness, &owner, &owned] {
      owned.opened = Open(harness, TwoButtons(), std::ref(owner));
      owned.ways = WaysOutOf(*owned.opened.dialog);
    });
  });
}

void TestTheOwnerClosingGoesToTheWayOutHookAsItsOwn() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  Owned owned;
  OpenOwnedLater(harness, owner, owned);

  Expect(harness.Run({Messages(), Messages(), Messages(app::Close{1}),
                      Messages(), Messages()}) == 1);

  Expect(owned.ways && *owned.ways == std::vector{WayOut::kOwnerClosed});
}

void TestADialogTheAppClosedCallsNoWayOutHook() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  Owned owned;
  OpenOwnedLater(harness, owner, owned);
  owner.OnFocused([&owner, &owned](bool /*focused*/) {
    owned.opened.dialog->Close();
    owner.Close();
  });

  Expect(harness.Run({Messages(), Messages(), Messages(),
                      Messages(app::Focus{.window = 1, .focused = true}),
                      Messages()}) == 1);

  Expect(owned.ways && owned.ways->empty());
}

void TestAFinishedDialogCallsNoButtonHook() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());
  auto pressed = 0;
  auto &state = DialogFrame::State(*opened.dialog);
  state.on_button_ = [&](std::size_t /*index*/) {
    ++pressed;
    state.Finish([] {});
  };

  Expect(harness.Run({Messages(Click(kSecondButton), Click(kSecondButton))}) ==
         1);

  Expect(pressed == 1);
}

void TestFinishClosesOnceAndRunsItsFunctionInALaterTurn() {
  Harness harness;
  const Opened opened = Open(harness, TwoButtons());
  auto ran = 0;
  auto during_press = -1;
  auto &state = DialogFrame::State(*opened.dialog);
  state.on_button_ = [&](std::size_t /*index*/) {
    state.Finish([&ran] { ++ran; });
    state.Finish([&ran] { ran += 10; });
    during_press = ran;
  };

  Expect(harness.Run({Messages(Click(kSecondButton))}) == 1);

  Expect(during_press == 0);
  Expect(ran == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheContentGoesBetweenTheTextAndTheButtons();
  TestAShapeWithNoCloseButtonMakesAWindowWithoutOne();
  TestAShapeIsTheWindowsHeight();
  TestAShapeThatAllowsNoButtonHasNoRowOfThem();
  TestANewTextReplacesTheDialogsText();
  TestARefusedTextGivesTheLabelsErrorAndKeepsTheOld();
  TestAButtonIsDisabledByItsPlaceInTheRow();
  TestEnterPressesNothingWhileTheDefaultButtonIsDisabled();
  TestContentTheWindowRefusesShowsNothing();
  TestAButtonsPressGoesToItsHookAndNotToTheAnswer();
  TestEnterPressesTheDefaultButtonThroughItsHook();
  TestEscapeGoesToTheWayOutHookAsEscape();
  TestTheCloseButtonGoesToTheWayOutHookAsItsOwn();
  TestTheOwnerClosingGoesToTheWayOutHookAsItsOwn();
  TestADialogTheAppClosedCallsNoWayOutHook();
  TestAFinishedDialogCallsNoButtonHook();
  TestFinishClosesOnceAndRunsItsFunctionInALaterTurn();
  return check_status();
}
