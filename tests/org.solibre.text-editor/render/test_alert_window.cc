// Covers: text-editor R27, Alerts, Reference cases
//
// An alert window over the whole worker: its size, each alert's text and
// buttons, a click on each button, Enter on the default, Escape, the close
// button and Super+W as Escape, no handler after the owner has destroyed it,
// and the Save changes and Not text alerts matching their reference.
#include "alert_window.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../org.solibre.display/render/reference.h"
#include "../../org.solibre.toolkit/loopback_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "core/editor_state.h"
#include "core/layout.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "solibre/toolkit/types.h"

// The numbers are ids, sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::SizeD;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::testing::Expect;
using solibre::texteditor::AlertKind;
using solibre::texteditor::AlertWindow;
using solibre::texteditor::Button;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::FocusAndClick;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;
using solibre::toolkit::testing::TextNode;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kEscape = 0xff1b;
const std::string kBundle = "/system/current/applications/text-editor.app";
const std::string kOpenQuote = "\xE2\x80\x9C";
const std::string kCloseQuote = "\xE2\x80\x9D";

// What an alert tells the tests: the buttons pressed, and the escapes and
// closes.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  Rig() : JoinedRig(StageOptions{1, false, kBundle, 1280, 720}) {
    AlertWindow::Handlers handlers;
    handlers.on_pressed = [this](Button button) { pressed.push_back(button); };
    handlers.on_escaped = [this] { ++escaped; };
    handlers.on_closed = [this] { ++closed; };
    alert =
        std::make_unique<AlertWindow>(joined.application, std::move(handlers));
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    Worker().KeepFrames();
  }

  std::unique_ptr<AlertWindow> alert;
  std::vector<Button> pressed;
  int escaped = 0;
  int closed = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

template <typename Message>
std::vector<Message> Sent(const Rig &rig) {
  std::vector<Message> found;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *one = std::get_if<Message>(&message)) {
      found.push_back(*one);
    }
  }
  return found;
}

std::string Quoted(const std::string &name) {
  return kOpenQuote + name + kCloseQuote;
}

void Press(Rig &rig, std::uint32_t keysym) {
  Expect(
      rig.Worker().Core().OnCore(worker_if::Focus{kWindow, true}).has_value());
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{kWindow, keysym, "", true})
             .has_value());
}

// Clicks the button holding `text`.
void ClickButton(Rig &rig, const std::string &text) {
  const auto &tree = rig.Loop().Mirror().Committed(kWindow)->tree;
  const auto layout = rig.Worker().Laid(tree, SizeD{420, 160});
  const std::uint32_t button = ButtonWith(rig.Loop(), text);
  Expect(button != 0);
  FocusAndClick(rig.Worker(), BoxOf(layout, button), kWindow);
}

// An alert case: what it is for, the text it says and the buttons.
struct Case {
  AlertKind kind;
  int error;
  std::string text;
  std::vector<std::string> buttons;
  std::vector<Button> answers;
};

std::vector<Case> Cases() {
  const std::string name = Quoted("notes.txt");
  return {
      {AlertKind::kNotAFile,
       0,
       name + " can't be opened because it isn't a file.",
       {"OK"},
       {Button::kOk}},
      {AlertKind::kNoMemory,
       0,
       name + " can't be opened because there isn't enough memory.",
       {"OK"},
       {Button::kOk}},
      {AlertKind::kNotText,
       0,
       name + " can't be opened because it isn't UTF-8 text.",
       {"OK"},
       {Button::kOk}},
      {AlertKind::kOpenFailed,
       EACCES,
       name + " can't be opened: Permission denied",
       {"OK"},
       {Button::kOk}},
      {AlertKind::kSaveFailed,
       ENOSPC,
       name + " couldn't be saved: No space left on device",
       {"OK"},
       {Button::kOk}},
      {AlertKind::kReplace,
       0,
       name + " already exists. Replace it?",
       {"Cancel", "Replace"},
       {Button::kCancel, Button::kReplace}},
      {AlertKind::kSaveChanges,
       0,
       "Save changes to " + name + "?",
       {"Don't Save", "Cancel", "Save"},
       {Button::kDontSave, Button::kCancel, Button::kSave}},
  };
}

// Covers: text-editor R27, Alerts: 420 by 160, not resizable, titled Text
// Editor.
void TestTheWindowIsAsTheSpecSays() {
  Rig rig;
  Expect(rig.alert->Open(AlertKind::kNotText, "notes.txt", 0));

  rig.RunWithNothingRejected();

  const auto creates = Sent<app::CreateWindow>(rig);
  Expect(creates.size() == 1);
  Expect(!creates.empty() && creates[0].title == "Text Editor");
  Expect(!creates.empty() && creates[0].width == 420 &&
         creates[0].height == 160);
  Expect(!creates.empty() && !creates[0].resizable);
}

// Covers: text-editor R27, Alerts: each alert says its text and has its
// buttons in order.
void TestEachAlertSaysItsTextWithItsButtons() {
  for (const Case &each : Cases()) {
    Rig rig;
    Expect(rig.alert->Open(each.kind, "notes.txt", each.error));

    rig.RunWithNothingRejected();

    Expect(TextNode(rig.Loop(), each.text) != 0);
    std::uint32_t before = 0;
    for (const std::string &button : each.buttons) {
      const std::uint32_t node = ButtonWith(rig.Loop(), button);
      Expect(node > before);
      before = node;
    }
  }
}

// Covers: text-editor R27: a click on each button tells the owner that button.
void TestAClickOnAButtonTellsTheOwnerWhichButton() {
  for (const Case &each : Cases()) {
    for (std::size_t at = 0; at < each.buttons.size(); ++at) {
      Rig rig;
      Expect(rig.alert->Open(each.kind, "notes.txt", each.error));
      rig.Loop().Then(
          [&rig, text = each.buttons[at]] { ClickButton(rig, text); });

      rig.RunWithNothingRejected();

      Expect(rig.pressed == std::vector<Button>{each.answers[at]});
      Expect(rig.escaped == 0);
    }
  }
}

// Covers: text-editor R27: Enter presses the last button, the default.
void TestEnterPressesTheLastButton() {
  for (const Case &each : Cases()) {
    Rig rig;
    Expect(rig.alert->Open(each.kind, "notes.txt", each.error));
    rig.Loop().Then([&rig] { Press(rig, kReturn); });

    rig.RunWithNothingRejected();

    Expect(rig.pressed == std::vector<Button>{each.answers.back()});
  }
}

// Covers: text-editor R27: Escape tells the owner, and the alert stays until
// the owner closes it.
void TestEscapeTellsTheOwnerAndLeavesTheAlert() {
  Rig rig;
  Expect(rig.alert->Open(AlertKind::kSaveChanges, "notes.txt", 0));
  rig.Loop().Then([&rig] { Press(rig, kEscape); });
  rig.Loop().Then([&rig] {
    Expect(rig.escaped == 1);
    Expect(rig.pressed.empty());
    Expect(Sent<app::DestroyWindow>(rig).empty());
  });

  rig.RunWithNothingRejected();
}

// Covers: text-editor R27: the close button, which Super+W is too, is Escape.
void TestTheCloseButtonIsEscape() {
  Rig rig;
  Expect(rig.alert->Open(AlertKind::kReplace, "notes.txt", 0));
  rig.Loop().Then([&rig] {
    Expect(rig.Worker().Core().OnCore(worker_if::Close{kWindow}).has_value());
  });
  rig.Loop().Then([&rig] {
    Expect(rig.escaped == 1);
    Expect(Sent<app::DestroyWindow>(rig).empty());
  });

  rig.RunWithNothingRejected();
}

// Covers: text-editor R27: closing destroys the window and tells the owner
// once, in the turn after.
void TestClosingTheAlertTellsTheOwnerOnce() {
  Rig rig;
  Expect(rig.alert->Open(AlertKind::kNotText, "notes.txt", 0));
  rig.Loop().Then([&rig] {
    rig.alert->Close();
    Expect(rig.closed == 0);
  });
  rig.Loop().Then([&rig] { Expect(rig.closed == 1); });

  rig.RunWithNothingRejected();

  Expect(rig.closed == 1);
  Expect(Sent<app::DestroyWindow>(rig).size() == 1);
}

// Covers: text-editor R27: an alert its owner has destroyed runs no handler,
// whatever keys and clicks reach the window in the turn.
void TestADestroyedAlertRunsNoHandler() {
  Rig rig;
  Expect(rig.alert->Open(AlertKind::kReplace, "notes.txt", 0));
  rig.Loop().Then([&rig] {
    rig.alert.reset();
    Press(rig, kReturn);
    Press(rig, kEscape);
  });

  rig.RunWithNothingRejected();

  Expect(rig.pressed.empty());
  Expect(rig.escaped == 0);
  Expect(rig.closed == 0);
}

// Covers: text-editor R27: a display that refuses the window leaves none.
void TestADisplayThatRefusesTheWindowLeavesNone() {
  Rig rig;
  const solibre::toolkit::Size small{64, 64};
  for (int made = 0; made < 256; ++made) {
    Expect(rig.joined.application.CreateWindow("w", small, small, true)
               .has_value());
  }

  Expect(!rig.alert->Open(AlertKind::kNotText, "notes.txt", 0));
}

// The frame of an alert, shown.
Image ShownAlert(AlertKind kind) {
  Rig rig;
  Expect(rig.alert->Open(kind, "notes.txt", 0));
  rig.RunWithNothingRejected();
  return rig.Worker().Frame(kWindow);
}

// The two images of one height, `left` then `right`, as one.
Image SideBySide(const Image &left, const Image &right) {
  Image both(left.width + right.width, left.height, 0);
  const auto at = [&both](int x, int y) {
    return (static_cast<std::size_t>(y) *
            static_cast<std::size_t>(both.width)) +
           static_cast<std::size_t>(x);
  };
  for (int y = 0; y < left.height; ++y) {
    for (int x = 0; x < left.width; ++x) {
      both.pixels.at(at(x, y)) = left.At(x, y);
    }
    for (int x = 0; x < right.width; ++x) {
      both.pixels.at(at(left.width + x, y)) = right.At(x, y);
    }
  }
  return both;
}

// Covers: text-editor R30, Reference cases (`alerts`): Save changes and Not
// text, side by side.
void TestTheAlertsMatchTheirReference() {
  const Image first = ShownAlert(AlertKind::kSaveChanges);
  const Image second = ShownAlert(AlertKind::kNotText);
  Expect(first.width == 420 && second.width == 420);
  const Image both = SideBySide(first, second);

  Expect(MatchesReference("alerts", both));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheWindowIsAsTheSpecSays();
  TestEachAlertSaysItsTextWithItsButtons();
  TestAClickOnAButtonTellsTheOwnerWhichButton();
  TestEnterPressesTheLastButton();
  TestEscapeTellsTheOwnerAndLeavesTheAlert();
  TestTheCloseButtonIsEscape();
  TestClosingTheAlertTellsTheOwnerOnce();
  TestADestroyedAlertRunsNoHandler();
  TestADisplayThatRefusesTheWindowLeavesNone();
  TestTheAlertsMatchTheirReference();
  return check_status();
}
