// Covers: file-tracking R28, R33, R40
//
// Text Editor's document read again while its window is shown, through the
// controller over a fake watcher: the text and the line ending replaced, and
// the refusals of the worker told to the framework, which takes the reload
// back only while the window has not yet held what `Read` gave.
// jscpd:ignore-start (each test names the symbols it uses)
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/app-framework/document.h>
#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/documents_rig.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/reload_turns.h"
#include "kit/unique_fd.h"
#include "text_document.h"
#include "view_menu.h"
// jscpd:ignore-end

// The numbers are ids and sizes.
// The names of the toolkit's test helpers come with them, as tests name no
// protocol header.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
namespace afx = solibre::appframework::testing;
using solibre::testing::Expect;

// Text Editor's documents under a controller over a fake watcher.
struct Reloading {
  Reloading()
      : rig(afx::ReloadOptions(), false,
            [this](solibre::toolkit::testing::Harness &harness) {
              return std::unique_ptr<solibre::appframework::Document>(
                  std::make_unique<solibre::texteditor::TextDocument>(
                      harness.App(), solibre::memory::HeapMemory(), *view));
            }) {
    view.emplace(rig.harness.App());
  }

  std::optional<solibre::texteditor::ViewMenu> view;
  afx::DocumentRig rig;
};

// The node of the text area of a document's window, which a first run of an
// open shows: it is the window's own.
std::uint32_t NotesAreaNode() {
  Reloading dry;
  dry.rig.files.contents[afx::kNotes] = "a";
  dry.rig.files.existing.insert(afx::kNotes);
  Expect(dry.rig.controller.Start().has_value());
  Expect(dry.rig.Turns({{.act = nullptr, .sent = {app::Open{afx::kNotes}}},
                        {.act = nullptr, .sent = {}}}) == 1);
  const auto areas = solibre::toolkit::testing::SentOf<app::SetTextArea>(
      dry.rig.harness.Platform());
  Expect(areas.size() == 2);
  return areas.back().node;
}

// Opens the notes holding `before`, lets the window hold it, changes the file
// to `after`, presses Reload, then runs the turns `then`.
void ReloadNotes(Reloading &reloading, const std::string &before,
                 const std::string &after, afx::Turns then = {},
                 afx::Turns typing = {}) {
  afx::DocumentRig &rig = reloading.rig;
  const std::uint32_t node = NotesAreaNode();
  rig.files.contents[afx::kNotes] = before;
  rig.files.existing.insert(afx::kNotes);
  Expect(rig.controller.Start().has_value());
  afx::Turns turns = {
      {.act = nullptr, .sent = {app::Open{afx::kNotes}}},
      {.act = nullptr,
       .sent = {app::AreaSet{.window = afx::kWindow, .node = node}}}};
  for (auto &turn : typing) {
    turns.push_back(std::move(turn));
  }
  for (auto &turn : afx::ChangedThenPress(
           [&rig, after] {
             rig.files.contents[afx::kNotes] = after;
             afx::ReportChanged(rig);
           },
           afx::kReload, std::move(then))) {
    turns.push_back(std::move(turn));
  }
  Expect(rig.Turns(std::move(turns)) == 1);
}

// The bytes of the texts the notes' text area was set to, in order.
std::vector<std::uint64_t> NotesTextSizes(Reloading &reloading) {
  std::vector<std::uint64_t> sizes;
  for (const auto &set : solibre::toolkit::testing::SentOf<app::SetAreaTextOut>(
           reloading.rig.harness.Platform())) {
    if (set.window == afx::kWindow) {
      sizes.push_back(set.text.bytes);
    }
  }
  return sizes;
}

// The text the notes' text area held after each change the app sent of it,
// in order: a text set (sealed, so read from the memory's seals in turn) or a
// change of a range.
std::vector<std::string> NotesTextHistory(Reloading &reloading) {
  auto &platform = reloading.rig.harness.Platform();
  std::vector<std::string> history;
  std::string text;
  std::size_t seals = 0;
  for (const auto &message : platform.Sent()) {
    if (const auto *set = std::get_if<app::SetAreaTextOut>(&message)) {
      const std::string &sealed = platform.text.sealed.at(seals++);
      if (set->window == afx::kWindow) {
        text = sealed;
        history.push_back(text);
      }
    } else if (const auto *change =
                   std::get_if<app::ChangeAreaTextOut>(&message);
               change && (change->window == afx::kWindow)) {
      text.replace(change->start, change->end - change->start, change->text);
      history.push_back(text);
    }
  }
  return history;
}

// The turns of a user who types `a`, then `b` after a pause of over a second,
// in the notes' text area `node`: the worker's theme and font first, which
// the toolkit waits for before it edits.
afx::Turns TypeAThenBAfterAPause(Reloading &reloading, std::uint32_t node) {
  const auto key = [node](char letter, std::uint64_t time) {
    const std::string text(1, letter);
    return app::Key{.window = afx::kWindow,
                    .keysym = static_cast<std::uint32_t>(letter),
                    .text = text,
                    .pressed = true,
                    .repeat = false,
                    .modifiers = 0,
                    .focus = static_cast<std::int32_t>(node),
                    .time = time};
  };
  auto &text = reloading.rig.harness.Platform().text;
  return {{.act = nullptr,
           .sent = {app::TextTheme{.text = text.Provide("theme"),
                                   .variant = app::ThemeVariant::kLight,
                                   .fonts = 1},
                    app::TextFont{solibre::kit::UniqueFd(::dup(1))},
                    app::Focus{.window = afx::kWindow, .focused = true}}},
          {.act = nullptr, .sent = {key('a', 100)}},
          {.act = nullptr, .sent = {key('b', 1500)}}};
}

const std::string kNoMemoryAlert =
    "\xE2\x80\x9Cnotes.txt\xE2\x80\x9D can't be opened because there isn't "
    "enough memory.";

// Covers: file-tracking R33, R28: a reload of a shown document sets the
// window's text, and the bar names the line ending read.
void TestAReloadReplacesTheShownTextAndTheEnding() {
  Reloading reloading;

  ReloadNotes(reloading, "one\ntwo\n", "x\r\ny\r\n");

  Expect(NotesTextSizes(reloading) == (std::vector<std::uint64_t>{8, 4}));
  Expect(reloading.rig.SaidText("UTF-8 \xC2\xB7 CRLF"));
  Expect(reloading.rig.TitleOf(afx::kWindow) == "notes.txt");
}

// Covers: file-tracking R33, R15: a text the worker refused before it held
// the reload's is the reload's refusal: No memory, the step taken back.
void TestARefusalBeforeTheWindowHeldTheReloadTakesTheReloadBack() {
  Reloading reloading;
  const std::uint32_t node = NotesAreaNode();

  ReloadNotes(
      reloading, "one\ntwo\n", "x\ny\n",
      {{.act = nullptr,
        .sent = {app::AreaRefused{.window = afx::kWindow,
                                  .node = node,
                                  .reason = app::AreaRefusal::kMemory}}},
       {.act = nullptr, .sent = {}},
       {.act = nullptr, .sent = {}}});

  Expect(reloading.rig.SaidText(kNoMemoryAlert));
  Expect(reloading.rig.ItemId("Edit", "Undo Reload") == 0);
}

// Covers: file-tracking R33: a reload the window held stays: its step on the
// stack, nothing said, the title clean.
void TestAReloadTheWindowHeldKeepsItsStep() {
  Reloading reloading;
  const std::uint32_t node = NotesAreaNode();

  ReloadNotes(reloading, "one\ntwo\n", "x\ny\n",
              {{.act = nullptr, .sent = {}},
               {.act = nullptr, .sent = {}},
               {.act = nullptr,
                .sent = {app::AreaSet{.window = afx::kWindow, .node = node}}},
               {.act = nullptr, .sent = {}},
               {.act = nullptr, .sent = {}}});

  Expect(!reloading.rig.SaidText(kNoMemoryAlert));
  Expect(reloading.rig.ItemId("Edit", "Undo Reload") != 0);
  Expect(reloading.rig.TitleOf(afx::kWindow) == "notes.txt");
}

// Covers: file-tracking R40 (acceptance), R15: type `a`, then `b` after a
// pause, Reload a file holding `xyz`, then Undo Reload and Undo twice: the
// window reads `ab`, `a`, then nothing, each typed letter a step of its own.
void TestTypedStepsAndTheReloadUndoOneByOne() {
  Reloading reloading;
  const std::uint32_t node = NotesAreaNode();
  // The window holds the reloaded text before the first Undo.
  afx::Turns undo = {
      {.act = nullptr, .sent = {}},
      {.act = nullptr, .sent = {}},
      {.act = nullptr,
       .sent = {app::AreaSet{.window = afx::kWindow, .node = node}}},
      {.act = nullptr, .sent = {}}};
  for (int step = 0; step < 3; ++step) {
    undo.push_back({.act = nullptr, .sent = {app::Picked{afx::kUndo}}});
    undo.push_back({.act = nullptr, .sent = {}});
  }

  ReloadNotes(reloading, "", "xyz", std::move(undo),
              TypeAThenBAfterAPause(reloading, node));

  Expect(NotesTextHistory(reloading) ==
         (std::vector<std::string>{"", "a", "ab", "xyz", "ab", "a", ""}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestAReloadReplacesTheShownTextAndTheEnding();
  TestARefusalBeforeTheWindowHeldTheReloadTakesTheReloadBack();
  TestAReloadTheWindowHeldKeepsItsStep();
  TestTypedStepsAndTheReloadUndoOneByOne();
  return check_status();
}
