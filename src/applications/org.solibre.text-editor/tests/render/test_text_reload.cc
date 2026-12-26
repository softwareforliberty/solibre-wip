// Covers: file-tracking R28, R33
//
// Text Editor's document read again while its window is shown, through the
// controller over a fake watcher: the text and the line ending replaced, and
// the refusals of the worker told to the framework, which takes the reload
// back only while the window has not yet held what `Read` gave.
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/app-framework/document.h>
#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/documents_rig.h"
#include "../../../../libraries/org.solibre.app-framework/tests/support/reload_turns.h"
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
  Expect(dry.rig.Turns({{nullptr, {app::Open{afx::kNotes}}}, {nullptr, {}}}) ==
         1);
  const auto areas = solibre::toolkit::testing::SentOf<app::SetTextArea>(
      dry.rig.harness.Platform());
  Expect(areas.size() == 2);
  return areas.back().node;
}

// Opens the notes holding `before`, lets the window hold it, changes the file
// to `after`, presses Reload, then runs the turns `then`.
void ReloadNotes(Reloading &reloading, const std::string &before,
                 const std::string &after, afx::Turns then = {}) {
  afx::DocumentRig &rig = reloading.rig;
  const std::uint32_t node = NotesAreaNode();
  rig.files.contents[afx::kNotes] = before;
  rig.files.existing.insert(afx::kNotes);
  Expect(rig.controller.Start().has_value());
  afx::Turns turns = {{nullptr, {app::Open{afx::kNotes}}},
                      {nullptr, {app::AreaSet{afx::kWindow, node}}}};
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
      {{nullptr,
        {app::AreaRefused{afx::kWindow, node, app::AreaRefusal::kMemory}}},
       {nullptr, {}},
       {nullptr, {}}});

  Expect(reloading.rig.SaidText(kNoMemoryAlert));
  Expect(reloading.rig.ItemId("Edit", "Undo Reload") == 0);
}

// Covers: file-tracking R33: a reload the window held stays: its step on the
// stack, nothing said, the title clean.
void TestAReloadTheWindowHeldKeepsItsStep() {
  Reloading reloading;
  const std::uint32_t node = NotesAreaNode();

  ReloadNotes(reloading, "one\ntwo\n", "x\ny\n",
              {{nullptr, {}},
               {nullptr, {}},
               {nullptr, {app::AreaSet{afx::kWindow, node}}},
               {nullptr, {}},
               {nullptr, {}}});

  Expect(!reloading.rig.SaidText(kNoMemoryAlert));
  Expect(reloading.rig.ItemId("Edit", "Undo Reload") != 0);
  Expect(reloading.rig.TitleOf(afx::kWindow) == "notes.txt");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestAReloadReplacesTheShownTextAndTheEnding();
  TestARefusalBeforeTheWindowHeldTheReloadTakesTheReloadBack();
  TestAReloadTheWindowHeldKeepsItsStep();
  return check_status();
}
