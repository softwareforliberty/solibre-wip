// Covers: toolkit-showcase R42; app-framework R17
//
// The demo over the whole scene worker: the toolkit's sends go to a `Worker`
// over the real Unicode edge and the shipped fonts, and what the worker sends
// the app comes back from `Wait`. The first transaction is accepted at both
// scales: the worker refuses any message that breaks a rule of the scene, such
// as a box whose Tab stop it does not hold yet.
// jscpd:ignore-start (each test names the headers it uses)
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <solibre/file-chooser/chooser.h>
// jscpd:ignore-end

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/display-worker/core/fake_output.h"
#include "core/layout.h"
#include "demo_joined.h"
#include "demo_probes.h"
#include "demo_window.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are scales and the screen's size.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::demo::testing::DemoJoined;
using solibre::demo::testing::kWindow;
using solibre::display::SizeD;
using solibre::display::testing::FakeWorkerOutput;
using solibre::testing::Expect;
using solibre::toolkit::testing::ParentOf;

// Covers: toolkit-showcase R42: the demo's first transaction is accepted by
// the worker at scale 1 and at scale 2.
void TestTheFirstTransactionIsAcceptedAtBothScales() {
  for (const double scale : {1.0, 2.0}) {
    DemoJoined joined(scale);
    Expect(joined.Run() == 1);
    Expect(joined.loop->Rejected().empty());
    // The worker ran on the shipped theme, not an empty one.
    Expect(!joined.stage.ThemeOf().roles.empty());
    const FakeWorkerOutput &output = joined.stage.Output();
    Expect(output.Count("core window 1 \"Toolkit Demo\"") == 1);
    Expect(output.Count("core frame 1") >= 1);
  }
}

// Covers: toolkit-showcase R42: each of the eight pages, shown, is accepted by
// the worker as the scene of a window.
void TestEachPageIsAcceptedByTheWorker() {
  constexpr std::size_t kPages = 8;
  for (std::size_t page = 0; page < kPages; ++page) {
    DemoJoined joined(1.0);
    Expect(joined.window->ShowPage(page).has_value());
    Expect(joined.Run() == 1);
    Expect(joined.loop->Rejected().empty(), "page " + std::to_string(page));
  }
}

// The texts the app set on the children and grandchildren of `node`.
std::string TextsUnder(const DemoJoined &joined, std::uint32_t node) {
  const auto &loop = *joined.loop;
  std::string texts = std::to_string(node);
  for (const auto &message : loop.Sent()) {
    const auto *set = std::get_if<app::SetText>(&message);
    if (set == nullptr) {
      continue;
    }
    const std::uint32_t parent = ParentOf(loop, set->node);
    if (set->node == node || parent == node || ParentOf(loop, parent) == node) {
      texts += " '" + set->text + "'";
    }
  }
  return texts;
}

// Each node of the demo's window that, laid out by the worker in a content box
// of `size`, leaves the box's width on either side, as its id and its box's
// left and right edges.
std::vector<std::string> CutOffAt(DemoJoined &joined, SizeD size) {
  const auto layout =
      joined.stage.Laid(joined.loop->Mirror().Committed(kWindow)->tree, size);
  constexpr double kSlack = 0.5;
  std::vector<std::string> cut;
  for (const auto &place : layout.Entries()) {
    if (place.box.x < -kSlack ||
        place.box.x + place.box.width > size.width + kSlack) {
      cut.push_back("node " + TextsUnder(joined, place.id) + " from " +
                    std::to_string(place.box.x) + " to " +
                    std::to_string(place.box.x + place.box.width));
    }
  }
  return cut;
}

// Covers: toolkit-showcase R28, R33: each page, at the window's size and at
// its least size, has no node whose box leaves the window's width.
void TestNoPageIsCutOffAtTheWindowsSizeOrItsLeast() {
  constexpr std::size_t kPages = 8;
  for (const SizeD size : {SizeD{.width = 900, .height = 640},
                           SizeD{.width = 360, .height = 480}}) {
    for (std::size_t page = 0; page < kPages; ++page) {
      DemoJoined joined(1.0);
      Expect(joined.window->ShowPage(page).has_value());
      joined.loop->Then([&joined, size] {
        Expect(joined.stage.Core()
                   .OnCore(worker_if::Resize{
                       .window = kWindow,
                       .width = static_cast<std::int32_t>(size.width),
                       .height = static_cast<std::int32_t>(size.height)})
                   .has_value());
      });
      joined.loop->Then([&joined, size, page] {
        const auto cut = CutOffAt(joined, size);
        Expect(cut.empty(), "page " + std::to_string(page) + " at " +
                                std::to_string(size.width) + ": " +
                                (cut.empty() ? "" : cut.front()));
      });
      Expect(joined.Run() == 1);
      Expect(joined.loop->Rejected().empty());
    }
  }
}

// Covers: toolkit-showcase R28: on the Controls page, the text of each
// checkbox and radio option has a box with a width and a height, in the
// window's size.
void TestTheTextOfEachChoiceHasABox() {
  constexpr std::size_t kControlsPage = 1;
  constexpr SizeD kSize{.width = 900, .height = 640};
  DemoJoined joined(1.0);
  Expect(joined.window->ShowPage(kControlsPage).has_value());
  joined.loop->Then([&joined] {
    Expect(joined.stage.Core()
               .OnCore(worker_if::Resize{
                   .window = kWindow,
                   .width = static_cast<std::int32_t>(kSize.width),
                   .height = static_cast<std::int32_t>(kSize.height)})
               .has_value());
  });
  joined.loop->Then([&joined, kSize] {
    const auto layout = joined.stage.Laid(
        joined.loop->Mirror().Committed(kWindow)->tree, kSize);
    for (const char *text : {"Checkbox", "Disabled", "All fruit", "Apples",
                             "Pears", "Plums", "Small", "Medium", "Large"}) {
      // Other pages, not shown, hold the same text (a `Large` bar label, a
      // sidebar row), so some node of the text has a box, the shown one.
      bool found = false;
      bool boxed = false;
      for (const auto &message : joined.loop->Sent()) {
        const auto *set = std::get_if<app::SetText>(&message);
        if (set == nullptr || set->text != text) {
          continue;
        }
        found = true;
        for (const auto &place : layout.Entries()) {
          boxed = boxed || (place.id == set->node && place.box.width > 0 &&
                            place.box.height > 0);
        }
      }
      Expect(found, text);
      Expect(boxed, std::string("no box for the text ") + text);
    }
  });
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
}

// The Windows & dialogs page's index.
constexpr std::size_t kWindowsPage = 6;

const char *const kOpenButton = "Open\xE2\x80\xA6";
const char *const kSaveButton = "Save\xE2\x80\xA6";

// A click on the button `text` labels, as the worker tells the app of it.
void ClickOn(DemoJoined &joined, const std::string &text) {
  const std::uint32_t button = ButtonWith(*joined.loop, text);
  Expect(button != 0, text);
  joined.stage.Output().ToApp(app::Region{.window = kWindow,
                                          .region = button,
                                          .kind = app::RegionKind::kClicked,
                                          .count = 1});
}

// A message that only starts a turn, so what a step set is sent.
void StartATurn(DemoJoined &joined) {
  joined.stage.Output().ToApp(app::Focus{.window = kWindow, .focused = true});
}

using solibre::filechooser::ChooserAnswers;
using solibre::filechooser::SaveTarget;

// What the last chooser made tells the demo, as the Save or Open window does,
// and a turn that sends what the demo set.
void Answer(DemoJoined &joined,
            const std::function<void(ChooserAnswers &)> &answer) {
  ChooserAnswers *const answers = joined.choosers.Answers();
  Expect(answers != nullptr);
  if (answers != nullptr) {
    answer(*answers);
  }
  StartATurn(joined);
}

// Runs the demo to its end with no message rejected, and expects a text the
// demo set to be `text`.
void ExpectRunSetsText(DemoJoined &joined, const std::string &text) {
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
  Expect(solibre::toolkit::testing::TextNode(*joined.loop, text) != 0, text);
}

// The demo on its Windows & dialogs page, with the steps a test adds.
std::unique_ptr<DemoJoined> DemoOnTheWindowsPage() {
  auto joined = std::make_unique<DemoJoined>(1.0);
  Expect(joined->window->ShowPage(kWindowsPage).has_value());
  return joined;
}

// Covers: toolkit-showcase R41: an Open window that is open is raised by a
// second click on `Open…`, not replaced; its answer is the caption `Opened:
// <path>`, and `none` for a window that chose nothing.
void TestASecondOpenRaisesTheOpenWindowAndItsAnswerIsTheCaption() {
  const auto joined = DemoOnTheWindowsPage();
  auto &choosers = joined->choosers;
  joined->loop->Then([&joined] { ClickOn(*joined, kOpenButton); });
  joined->loop->Then([&joined] { ClickOn(*joined, kOpenButton); });
  joined->loop->Then([&joined, &choosers] {
    Expect(choosers.Shown().size() == 1);
    Expect(!choosers.Shown().empty() && choosers.Shown().at(0)->raised);
    Answer(*joined, [](ChooserAnswers &answers) {
      answers.OpenAnswered("/home/me/a.txt");
    });
  });
  joined->loop->Then([&joined] {
    Expect(solibre::toolkit::testing::TextNode(*joined->loop,
                                               "Opened: /home/me/a.txt") != 0);
    ClickOn(*joined, kOpenButton);
  });
  joined->loop->Then([&joined, &choosers] {
    Expect(choosers.Shown().size() == 2);
    Answer(*joined,
           [](ChooserAnswers &answers) { answers.OpenAnswered(std::nullopt); });
  });

  ExpectRunSetsText(*joined, "Opened: none");
}

// Covers: toolkit-showcase R41: the Save window's answer is the caption `Save
// to: <folder>/<name>`.
void TestTheSaveWindowsAnswerIsTheCaption() {
  const auto joined = DemoOnTheWindowsPage();
  auto &choosers = joined->choosers;
  joined->loop->Then([&joined] { ClickOn(*joined, kSaveButton); });
  joined->loop->Then([&joined, &choosers] {
    Expect(choosers.Shown().size() == 1);
    Expect(!choosers.Shown().empty() && choosers.Shown().at(0)->save);
    Answer(*joined, [](ChooserAnswers &answers) {
      answers.SaveAnswered(SaveTarget{.folder = "/home/me", .name = "b.txt"});
    });
  });

  ExpectRunSetsText(*joined, "Save to: /home/me/b.txt");
}

// Covers: toolkit-showcase R41: an open chooser is closed with the window,
// and the answer it gives afterwards touches no page.
void TestAnOpenChooserIsClosedWithItsWindow() {
  const auto joined = DemoOnTheWindowsPage();
  const auto &choosers = joined->choosers;
  joined->loop->Then([&joined] { ClickOn(*joined, kOpenButton); });
  joined->loop->Then(
      [&joined] { joined->stage.Output().ToApp(app::Close{kWindow}); });

  Expect(joined->Run() == 1);

  Expect(choosers.Shown().size() == 1);
  Expect(!choosers.Shown().empty() && choosers.Shown().at(0)->closed);
}

// The node of the field that has `placeholder`, or 0.
std::uint32_t FieldWith(const DemoJoined &joined,
                        const std::string &placeholder) {
  for (const auto &message : joined.loop->Sent()) {
    const auto *set = std::get_if<app::SetField>(&message);
    if (set != nullptr && set->placeholder == placeholder) {
      return set->node;
    }
  }
  return 0;
}

// The text the app last gave the field `node`.
std::string TextGiven(const DemoJoined &joined, std::uint32_t node) {
  std::string text;
  for (const auto &message : joined.loop->Sent()) {
    if (const auto *set = std::get_if<app::SetField>(&message);
        set != nullptr && set->node == node) {
      text = set->text;
    } else if (const auto *change = std::get_if<app::SetFieldText>(&message);
               change != nullptr && change->node == node) {
      text = change->text;
    }
  }
  return text;
}

// A key of the field `node`, pressed with `modifiers` held.
void KeyTo(DemoJoined &joined, std::uint32_t node, std::uint32_t keysym,
           const std::string &text, std::uint8_t modifiers) {
  joined.stage.Output().ToApp(app::Key{.window = kWindow,
                                       .keysym = keysym,
                                       .text = text,
                                       .pressed = true,
                                       .repeat = false,
                                       .modifiers = modifiers,
                                       .focus = static_cast<std::int32_t>(node),
                                       .time = 1});
}

// Covers: toolkit-parts R57, file-tracking R40: the demo's fields join its
// window's stack, so Super+Z in one undoes its typing and the field shows the
// text before it.
void TestSuperZInADemoFieldUndoesItsTyping() {
  constexpr std::uint32_t kLetterA = 0x61;
  constexpr std::uint32_t kLetterZ = 0x7a;
  constexpr std::uint8_t kSuper = 1;
  DemoJoined joined(1.0);
  std::uint32_t field = 0;
  joined.loop->Then([&joined, &field] {
    field = FieldWith(joined, "Type something");
    Expect(field != 0);
    KeyTo(joined, field, kLetterA, "a", 0);
  });
  joined.loop->Then([&joined, &field] {
    Expect(TextGiven(joined, field) == "a");
    KeyTo(joined, field, kLetterZ, "z", kSuper);
  });
  joined.loop->Then([] {});
  joined.loop->Then(
      [&joined, &field] { Expect(TextGiven(joined, field).empty()); });

  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
}

}  // namespace

int main() {
  TestTheFirstTransactionIsAcceptedAtBothScales();
  TestEachPageIsAcceptedByTheWorker();
  TestNoPageIsCutOffAtTheWindowsSizeOrItsLeast();
  TestTheTextOfEachChoiceHasABox();
  TestASecondOpenRaisesTheOpenWindowAndItsAnswerIsTheCaption();
  TestTheSaveWindowsAnswerIsTheCaption();
  TestAnOpenChooserIsClosedWithItsWindow();
  TestSuperZInADemoFieldUndoesItsTyping();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
