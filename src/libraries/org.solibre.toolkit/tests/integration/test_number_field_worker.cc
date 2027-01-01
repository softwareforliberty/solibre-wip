// Covers: basic-widgets R1, R3, R4, R20, R21, R22, R23, R25, R28
//
// The number field over the whole app and worker: its typed text joins no step
// of the window's undo stack, Super+Z in its field undoes only the text typed
// since the last commit, step or set, clicks and keys reach the app, and its
// look, also after the worker is replaced.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../api/harness.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "../pixels.h"
#include "../replaced_worker.h"
#include "core/layout.h"
#include "core/tokens.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "solibre/toolkit/collapsible_section.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/number_field.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"
// jscpd:ignore-end

// The numbers are sizes, keysyms and the spec's values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::RectF;
using solibre::display::Variant;
using solibre::testing::Expect;
using solibre::toolkit::CollapsibleSection;
using solibre::toolkit::Column;
using solibre::toolkit::NumberField;
using solibre::toolkit::TextField;
using solibre::toolkit::Window;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::GiveTheWorker;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::NodesOf;
using solibre::toolkit::testing::PixelOf;
using solibre::toolkit::testing::PixelsIn;
using solibre::toolkit::testing::SentToANewWorker;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kBackSpaceKey =
    solibre::toolkit::testing::kBackSpaceKey;
constexpr std::uint32_t kTabKey = 0xff09;
constexpr std::uint32_t kUpKey = 0xff52;
constexpr std::uint32_t kDownKey = 0xff54;
constexpr std::uint32_t kSuperKey = 0xffeb;
constexpr std::uint32_t kLetterZ = 0x7a;
constexpr solibre::display::SizeD kSize{.width = 320, .height = 200};

// The window of a rig.
Window &MadeWindow(JoinedRig &rig) {
  auto made = rig.joined.application.CreateWindow(
      "NumberField", {.width = 320, .height = 200});
  Expect(made.has_value());
  return made->get();
}

// A window of a number field holding 10 above a text field, for Tab to leave
// the number field for. The number field's field has the focus once the window
// does, and the window has an undo stack. With `in_section` the number field is
// the content of a collapsible section.
struct Rig : JoinedRig {
  explicit Rig(bool in_section = false)
      : JoinedRig(AppStage("")),
        window(MadeWindow(*this)),
        stack(window.UndoStack()) {
    KeepFrames(*this);
    auto content = window.SetContent(std::make_unique<Column>());
    Expect(content.has_value());
    if (in_section) {
      auto made = CollapsibleSection::Make(joined.application, "Size");
      Expect(made.has_value());
      section = &content->get().Add(std::move(*made))->get();
      number_field =
          &section->SetContent(std::make_unique<NumberField>())->get();
    } else {
      number_field =
          &content->get().Add(std::make_unique<NumberField>())->get();
    }
    Expect(content->get().Add(std::make_unique<TextField>()).has_value());
    Expect(number_field->SetValue(10).has_value());
    number_field->OnChanged([this](double value) { heard.push_back(value); });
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

  // The text of the number field's field as the app last gave it, typed or set.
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
  NumberField *number_field = nullptr;
  CollapsibleSection *section = nullptr;
  std::vector<double> heard;
  std::vector<std::string> texts;
};

void TestTypedTextJoinsNoStepOfTheWindowsUndoStack() {
  Rig rig;
  rig.Type("5");

  rig.RunWithNothingRejected();

  // The field took the key, and the window's stack holds no step of it.
  Expect(rig.number_field->Value() != 10);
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
  Expect(rig.number_field->Value() == 10);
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
  rig.Loop().Then(
      [&rig] { Expect(rig.number_field->SetValue(40).has_value()); });
  rig.Undo();
  rig.Note();
  rig.Retype("25");
  rig.Loop().Then([&rig] {
    Expect(rig.number_field->SetRange({.greatest = 20}).has_value());
  });
  rig.Undo();
  rig.Note();

  rig.RunWithNothingRejected();

  Expect(rig.texts == (std::vector<std::string>{"40", "20"}));
  Expect(rig.heard.empty());
}

// Covers: basic-widgets R22, R25: the click leaves the focus in the field, so
// Up still steps after it.
void TestAClickReachesTheAppAndLeavesTheFocus() {
  Rig rig;
  rig.ClickUp();
  rig.Note();
  rig.Key(kUpKey);

  rig.RunWithNothingRejected();

  Expect(rig.texts == std::vector<std::string>{"11"});
  Expect(rig.heard == (std::vector<double>{11, 12}));
}

// Covers: basic-widgets R1: a click reaches the app, and the worker draws the
// new number only once the app has sent it.
void TestAClickIsDrawnOnlyOnceTheAppHasAnswered() {
  Rig rig;
  RectF field;
  std::vector<std::uint32_t> before;
  const auto drawn = [&rig, &field] {
    return PixelsIn(rig.Worker().Frame(kWindow), field);
  };
  rig.Loop().Then([&] {
    const auto layout =
        rig.Worker().Laid(rig.Loop().Mirror().Committed(kWindow)->tree, kSize);
    field = BoxOf(layout, NodesOf(rig, app::NodeKind::kField, kWindow).front());
    before = drawn();
    solibre::toolkit::testing::Click(
        rig.Worker(),
        BoxOf(layout, NodesOf(rig, app::NodeKind::kButton, kWindow).front()));
    Expect(rig.heard.empty());
    Expect(drawn() == before);
  });
  rig.Loop().Then([&] {
    Expect(rig.heard == std::vector<double>{11});
    Expect(drawn() != before);
  });

  rig.RunWithNothingRejected();
}

// How the focus leaves the number field with text typed in it.
enum class Leaving : unsigned char { kTab, kDisabled, kCollapsed };

// Covers: basic-widgets R21: typed text is committed when the field loses
// focus, also because the app disabled or hid it.
void TestTypedTextIsCommittedHoweverTheFieldLosesFocus() {
  for (const Leaving leaving :
       {Leaving::kTab, Leaving::kDisabled, Leaving::kCollapsed}) {
    Rig rig(leaving == Leaving::kCollapsed);
    rig.Retype("25");
    if (leaving == Leaving::kTab) {
      rig.Tab();
    } else {
      // In a turn of the app's, which sends the change to the worker.
      rig.Loop().Then([&rig, leaving] {
        rig.joined.application.Post([&rig, leaving] {
          if (leaving == Leaving::kDisabled) {
            Expect(rig.number_field->SetEnabled(false).has_value());
          } else {
            rig.section->SetExpanded(false);
          }
        });
      });
    }

    rig.RunWithNothingRejected();

    const std::string how =
        "leaving " + std::to_string(static_cast<int>(leaving));
    Expect(rig.heard == std::vector<double>{25}, how);
    Expect(rig.number_field->Value() == 25, how);
  }
}

// Covers: basic-widgets R23
void TestAKeyReachesTheAppAlone() {
  Rig rig;
  std::vector<std::uint32_t> keys;
  rig.window.OnKey([&keys](const solibre::toolkit::Key &key) {
    keys.push_back(key.keysym);
  });
  rig.Key(kDownKey);
  rig.Key(kDownKey, "", false);
  rig.Note();

  rig.RunWithNothingRejected();

  Expect(rig.texts == std::vector<std::string>{"9"});
  Expect(rig.heard == std::vector<double>{9});
  Expect(keys.empty());
}

// Covers: basic-widgets R4
void TestAClickOnADisabledNumberFieldsButtonIsNotHeard() {
  Rig rig;
  Expect(rig.number_field->SetEnabled(false).has_value());
  rig.ClickUp();

  rig.RunWithNothingRejected();

  Expect(rig.heard.empty());
  Expect(rig.number_field->Value() == 10);
}

// Covers: basic-widgets R21
void TestTheWindowLosingKeyboardFocusCommitsNothing() {
  Rig rig;
  rig.Retype("25");
  rig.Loop().Then([&rig] {
    Expect(rig.Worker()
               .Core()
               .OnCore(solibre::toolkit::testing::worker_if::Focus{
                   .window = kWindow, .focused = false})
               .has_value());
  });
  rig.Note();

  rig.RunWithNothingRejected();

  Expect(rig.texts == std::vector<std::string>{"25"});
  Expect(rig.heard.empty());
}

// The pixel `along` units from the start of `box`, halfway down it.
std::uint32_t PixelAt(const solibre::display::testing::Image &image,
                      const RectF &box, int along) {
  return image.At(static_cast<int>(box.x) + along,
                  static_cast<int>(box.y + (box.height / 2))) &
         0xFFFFFFU;
}

// Whether a pixel of `box` is exactly `colour`, as the middle of a text's
// strokes is. The rounded corners are left out, as they show the window's
// background, which a text may share its color with.
bool Holds(const solibre::display::testing::Image &image, const RectF &box,
           std::uint32_t colour) {
  constexpr float kRadius = 6;
  const RectF between{.x = box.x + kRadius,
                      .y = box.y,
                      .width = box.width - (2 * kRadius),
                      .height = box.height};
  return std::ranges::any_of(PixelsIn(image, between), [colour](auto pixel) {
    return (pixel & 0xFFFFFFU) == colour;
  });
}

// Covers: basic-widgets R1, R20: a field with the two buttons one above the
// other at its end, in the theme's colors in light and in dark.
void TestTheLookInLightAndDark() {
  Rig rig;

  rig.RunWithNothingRejected();

  const auto &tree = rig.Loop().Mirror().Committed(kWindow)->tree;
  const auto layout = rig.Worker().Laid(tree, kSize);
  const auto buttons = NodesOf(rig, app::NodeKind::kButton, kWindow);
  const RectF field =
      BoxOf(layout, NodesOf(rig, app::NodeKind::kField, kWindow).front());
  const RectF up = BoxOf(layout, buttons.at(0));
  const RectF down = BoxOf(layout, buttons.at(1));
  Expect(field.width == 92 && field.height == 36);
  Expect(up.width == 24 && up.height == 18);
  Expect(down.width == 24 && down.height == 18);
  Expect(up.x == field.x + field.width + 4 && up.y == field.y);
  Expect(down.x == up.x && down.y == up.y + up.height);
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    const auto image = rig.Worker().Drawn(tree, kSize, variant);
    const auto colour = [&rig, variant](const char *role) {
      return PixelOf(solibre::display::ResolveColour(rig.Worker().ThemeOf(),
                                                     variant, role));
    };
    // The border is the field's edge, and its fill lies before its text.
    Expect(PixelAt(image, field, 0) == colour("field.border"));
    Expect(PixelAt(image, field, 4) == colour("field.fill"));
    Expect(Holds(image, field, colour("text.body")));
    for (const RectF &button : {up, down}) {
      Expect(PixelAt(image, button, 3) == colour("button.fill"));
      Expect(Holds(image, button, colour("button.text")));
    }
  }
}

// Covers: basic-widgets R3: a new worker shows the value, and the button its
// limit disables.
void TestAReplacedWorkerShowsTheSameNumberField() {
  Harness harness;
  auto &number_field = ContentOf<NumberField>(harness);
  Expect(number_field.SetValue(100).has_value());
  const auto replayed = SentToANewWorker(harness);
  Joined fresh({.scale = 1,
                .desktop = false,
                .bundle = "",
                .screen_width = 1280,
                .screen_height = 720});

  GiveTheWorker(replayed, fresh);

  std::vector<std::string> texts;
  std::vector<bool> enabled;
  for (const auto &message : replayed) {
    if (const auto *field = std::get_if<app::SetField>(&message)) {
      texts.push_back(field->text);
    }
    if (const auto *button = std::get_if<app::SetButton>(&message)) {
      enabled.push_back(button->item.enabled);
    }
  }
  Expect(texts == std::vector<std::string>{"100"});
  Expect(enabled == (std::vector<bool>{false, true}));
}

}  // namespace

int main() {
  TestTypedTextJoinsNoStepOfTheWindowsUndoStack();
  TestSuperZBeforeACommitUndoesTheTypedText();
  TestSuperZAfterACommitOrAStepKeepsTheNumber();
  TestTextTypedAfterACommitIsUndoneAndNoMore();
  TestSuperZAfterTheAppSetsTheValueKeepsIt();
  TestAClickReachesTheAppAndLeavesTheFocus();
  TestAClickIsDrawnOnlyOnceTheAppHasAnswered();
  TestTypedTextIsCommittedHoweverTheFieldLosesFocus();
  TestAKeyReachesTheAppAlone();
  TestAClickOnADisabledNumberFieldsButtonIsNotHeard();
  TestTheWindowLosingKeyboardFocusCommitsNothing();
  TestTheLookInLightAndDark();
  TestAReplacedWorkerShowsTheSameNumberField();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
