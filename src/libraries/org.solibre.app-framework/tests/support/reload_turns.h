// What the tests of Reload share: the notes document, the Changed alert's
// buttons, and the turns of a change, its alert and the press of a button.
#ifndef TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_RELOAD_TURNS_H_
#define TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_RELOAD_TURNS_H_

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "documents_rig.h"
#include "protocol/app.h"
#include "solibre/app-framework/document.h"
#include "solibre/file-operations/watcher.h"

namespace solibre::appframework::testing {

// The numbers are ids and buttons.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
using Turns = std::vector<DocumentRig::Turn>;

inline const std::string kNotes = "/users/user/notes.txt";
inline const std::string kEdited = " \xE2\x80\x94 Edited";
inline const std::string kChangedStart =
    "\xE2\x80\x9Cnotes.txt\xE2\x80\x9D was modified elsewhere and has "
    "diverged from this version. Reload it?";
// The Untitled document the start makes is the first; the notes are the
// second, in the window of that number, and an alert is the third window.
inline constexpr std::uint32_t kDocument = 2;
inline constexpr std::uint32_t kWindow = 2;
inline constexpr std::uint32_t kAlertWindow = 3;
// The Edit menu's Undo and Redo.
inline constexpr std::uint32_t kUndo = 8;
inline constexpr std::uint32_t kRedo = 9;
// The buttons of the Changed alert: Keep As-Is, then Reload.
inline constexpr std::uint32_t kKeepAsIs = 4;
inline constexpr std::uint32_t kReload = 6;

inline DocumentOptions ReloadOptions() {
  DocumentOptions options;
  options.edit_menu = true;
  return options;
}

inline display::protocol::app::Region ClickOn(std::uint32_t window,
                                              std::uint32_t node) {
  return display::protocol::app::Region{
      .window = window,
      .region = node,
      .kind = display::protocol::app::RegionKind::kClicked,
      .count = 1};
}

// Reports, as the watcher would, that the document's file changed.
inline void ReportChanged(DocumentRig &rig) {
  rig.watcher.Report({.key = kDocument,
                      .kind = fileoperations::WatchReport::Kind::kChanged,
                      .path = ""});
}

// Starts the rig, opens the notes (holding `hello`) in a first turn, then runs
// `turns`, and expects a clean end.
inline void OpenNotesThen(DocumentRig &rig, Turns turns) {
  rig.files.contents[kNotes] = "hello";
  rig.files.existing.insert(kNotes);
  solibre::testing::Expect(rig.controller.Start().has_value());
  turns.insert(
      turns.begin(),
      DocumentRig::Turn{.act = nullptr,
                        .sent = {display::protocol::app::Open{kNotes}}});
  solibre::testing::Expect(rig.Turns(std::move(turns)) == 1);
}

// The turns of a change `before` makes, the alert it shows, and the press of
// `button` of the alert in window `alert` (with `at_press` done as it comes),
// then `after`.
inline Turns ChangedThenPress(std::function<void()> before,
                              std::uint32_t button, Turns after = {},
                              std::function<void()> at_press = nullptr,
                              std::uint32_t alert = kAlertWindow) {
  Turns turns = {{.act = std::move(before), .sent = {}},
                 {.act = nullptr, .sent = {}},
                 {.act = nullptr, .sent = {}},
                 {.act = std::move(at_press), .sent = {ClickOn(alert, button)}},
                 {.act = nullptr, .sent = {}},
                 // The alert's window ends, and the document's has the focus
                 // again.
                 {.act = nullptr,
                  .sent = {display::protocol::app::Focus{.window = kWindow,
                                                         .focused = true}}},
                 {.act = nullptr, .sent = {}}};
  for (auto &turn : after) {
    turns.push_back(std::move(turn));
  }
  return turns;
}

// What the fake document read, in order.
inline std::vector<std::string> Reads(const DocumentRig &rig) {
  std::vector<std::string> only;
  for (const auto &event : rig.log.events) {
    if (event.starts_with("read ")) {
      only.push_back(event);
    }
  }
  return only;
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

}  // namespace solibre::appframework::testing

#endif  // TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_RELOAD_TURNS_H_
