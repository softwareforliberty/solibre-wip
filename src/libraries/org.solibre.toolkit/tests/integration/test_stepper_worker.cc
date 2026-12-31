// Covers: basic-widgets R28
//
// The stepper over the whole app and worker: its typed text joins no step of
// the window's undo stack, and Super+Z in its field undoes only the text typed
// since the last commit, step or set.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "core/layout.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/stepper.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"
// jscpd:ignore-end

// The numbers are sizes, keysyms and the spec's values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Stepper;
using solibre::toolkit::TextField;
using solibre::toolkit::Window;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::NodesOf;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kBackSpaceKey =
    solibre::toolkit::testing::kBackSpaceKey;
constexpr std::uint32_t kTabKey = 0xff09;
constexpr std::uint32_t kSuperKey = 0xffeb;
constexpr std::uint32_t kLetterZ = 0x7a;
constexpr solibre::display::SizeD kSize{.width = 320, .height = 200};

// The window of a rig.
Window &MadeWindow(JoinedRig &rig) {
  auto made = rig.joined.application.CreateWindow(
      "Stepper", {.width = 320, .height = 200});
  Expect(made.has_value());
  return made->get();
}

// A window of a stepper holding 10 above a text field, for Tab to leave the
// stepper for. The stepper's field has the focus once the window does, and the
// window has an undo stack.
struct Rig : JoinedRig {
  Rig()
      : JoinedRig(AppStage("")),
        window(MadeWindow(*this)),
        stack(window.UndoStack()) {
    KeepFrames(*this);
    auto content = window.SetContent(std::make_unique<Column>());
    Expect(content.has_value());
    auto placed = content->get().Add(std::make_unique<Stepper>());
    Expect(placed.has_value());
    stepper = &placed->get();
    Expect(content->get().Add(std::make_unique<TextField>()).has_value());
    Expect(stepper->SetValue(10).has_value());
    stepper->OnChanged([this](double value) { heard.push_back(value); });
    Loop().Then([this] { FocusWindow(*this, kWindow); });
  }

  // A key of the window, pressed unless `pressed` says, once the steps before
  // it have run.
  void Key(std::uint32_t keysym, const std::string &text = "",
           bool pressed = true) {
    Loop().Then([this, keysym, text, pressed] {
      Expect(Worker()
                 .Core()
                 .OnCore(solibre::toolkit::testing::worker_if::Key{
                     .window = kWindow,
                     .keysym = keysym,
                     .text = text,
                     .pressed = pressed})
                 .has_value());
    });
  }

  // Empties the field and types `text`.
  void Retype(const std::string &text) {
    for (int i = 0; i < 3; ++i) {
      Key(kBackSpaceKey);
    }
    Type(text);
  }

  void Type(const std::string &text) {
    for (const char each : text) {
      Key(static_cast<std::uint32_t>(each), std::string(1, each));
    }
  }

  void Enter() { Key(kReturnKey, "\r"); }
  void Tab() { Key(kTabKey, "\t"); }

  // Super+Z, with Super let go after it.
  void Undo() {
    Key(kSuperKey);
    Key(kLetterZ, "z");
    Key(kSuperKey, "", false);
  }

  // A click on the up button.
  void ClickUp() {
    Loop().Then([this] {
      const auto buttons = NodesOf(*this, app::NodeKind::kButton, kWindow);
      Expect(!buttons.empty());
      const auto layout =
          Worker().Laid(Loop().Mirror().Committed(kWindow)->tree, kSize);
      solibre::toolkit::testing::Click(Worker(),
                                       BoxOf(layout, buttons.front()));
    });
  }

  // The text of the stepper's field as the app last gave it, typed or set.
  [[nodiscard]] std::string Text() const {
    const std::uint32_t field =
        NodesOf(*this, app::NodeKind::kField, kWindow).front();
    std::string text;
    for (const auto &message : Loop().Sent()) {
      if (const auto *set = std::get_if<app::SetField>(&message);
          set && set->node == field) {
        text = set->text;
      }
      if (const auto *typed = std::get_if<app::SetFieldText>(&message);
          typed && typed->node == field) {
        text = typed->text;
      }
    }
    return text;
  }

  // Keeps the field's text, as it is once the steps before this one have run.
  void Note() {
    Loop().Then([this] { texts.push_back(Text()); });
  }

  Window &window;
  solibre::undo::UndoStack &stack;
  Stepper *stepper = nullptr;
  std::vector<double> heard;
  std::vector<std::string> texts;
};

void TestTypedTextJoinsNoStepOfTheWindowsUndoStack() {
  Rig rig;
  rig.Type("5");

  rig.RunWithNothingRejected();

  // The field took the key, and the window's stack holds no step of it.
  Expect(rig.stepper->Value() != 10);
  Expect(!rig.stack.CanUndo());
}

void TestSuperZBeforeACommitUndoesTheTypedText() {
  Rig rig;
  rig.Retype("25");
  rig.Undo();
  rig.Undo();
  rig.Note();

  rig.RunWithNothingRejected();

  Expect(rig.texts == std::vector<std::string>{"10"});
  Expect(rig.stepper->Value() == 10);
  Expect(rig.heard.empty());
}

// How a case commits.
enum class Commit : unsigned char { kEnter, kClick };

// What is typed over 10, how it is committed, and what the field then holds
// and the handler has heard.
struct Committed {
  std::string typed;
  Commit by;
  std::string text;
  std::vector<double> heard;
};

// After a commit, Super+Z leaves the committed number, once or twice, and
// leaving the field calls nothing more.
void ExpectSuperZKeepsTheCommitted(const Committed &committed) {
  for (const int undos : {1, 2}) {
    Rig rig;
    rig.Retype(committed.typed);
    if (committed.by == Commit::kEnter) {
      rig.Enter();
    } else {
      rig.ClickUp();
    }
    for (int i = 0; i < undos; ++i) {
      rig.Undo();
    }
    rig.Note();
    rig.Tab();
    rig.Note();

    rig.RunWithNothingRejected();

    Expect(rig.texts ==
           (std::vector<std::string>{committed.text, committed.text}));
    Expect(rig.heard == committed.heard);
  }
}

void TestSuperZAfterACommitOrAStepKeepsTheNumber() {
  ExpectSuperZKeepsTheCommitted(
      {.typed = "25", .by = Commit::kEnter, .text = "25", .heard = {25}});
  ExpectSuperZKeepsTheCommitted(
      {.typed = "25", .by = Commit::kClick, .text = "26", .heard = {26}});
  ExpectSuperZKeepsTheCommitted(
      {.typed = "250", .by = Commit::kEnter, .text = "100", .heard = {100}});
  ExpectSuperZKeepsTheCommitted(
      {.typed = "5", .by = Commit::kClick, .text = "6", .heard = {6}});
  ExpectSuperZKeepsTheCommitted(
      {.typed = "abc", .by = Commit::kEnter, .text = "10", .heard = {}});
}

void TestTextTypedAfterACommitIsUndoneAndNoMore() {
  Rig rig;
  rig.Retype("25");
  rig.Enter();
  rig.Type("7");
  rig.Note();
  rig.Undo();
  rig.Note();
  rig.Undo();
  rig.Note();

  rig.RunWithNothingRejected();

  Expect(rig.texts == (std::vector<std::string>{"257", "25", "25"}));
}

void TestSuperZAfterTheAppSetsTheValueKeepsIt() {
  Rig rig;
  rig.Retype("25");
  rig.Loop().Then([&rig] { Expect(rig.stepper->SetValue(40).has_value()); });
  rig.Undo();
  rig.Note();
  rig.Retype("25");
  rig.Loop().Then(
      [&rig] { Expect(rig.stepper->SetRange({.greatest = 20}).has_value()); });
  rig.Undo();
  rig.Note();

  rig.RunWithNothingRejected();

  Expect(rig.texts == (std::vector<std::string>{"40", "20"}));
  Expect(rig.heard.empty());
}

}  // namespace

int main() {
  TestTypedTextJoinsNoStepOfTheWindowsUndoStack();
  TestSuperZBeforeACommitUndoesTheTypedText();
  TestSuperZAfterACommitOrAStepKeepsTheNumber();
  TestTextTypedAfterACommitIsUndoneAndNoMore();
  TestSuperZAfterTheAppSetsTheValueKeepsIt();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
