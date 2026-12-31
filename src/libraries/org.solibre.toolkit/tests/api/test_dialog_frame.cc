// Covers: basic-widgets R30, R32, R35, R36, R38, R40
//
// The frame every dialog is made in, through a small dialog of the test's own,
// over a fake worker: the content between the text and the buttons, the
// window's height and close button, no button at all, a text and a button the
// dialog changes while it is open, and content the window refuses.
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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
using solibre::toolkit::detail::DialogFrame;
using solibre::toolkit::detail::DialogShape;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kReturn = 0xff0d;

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

Opened Open(Harness &harness, DialogShape shape) {
  auto dialog = std::make_shared<Framed>(harness.App());
  const auto result = DialogFrame::Open(harness.App(), dialog, std::nullopt,
                                        "Title", "The text", std::move(shape));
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
  return check_status();
}
