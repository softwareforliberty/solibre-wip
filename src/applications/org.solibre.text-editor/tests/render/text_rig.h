// What Text Editor's whole-run tests share: the app over the real worker, with
// fake files and folders, started as `main` starts it.
#ifndef TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_TEXT_RIG_H_
#define TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_TEXT_RIG_H_

#include <functional>
#include <string>

#include <solibre/app-framework/save_and_open.h>
#include <solibre/memory/memory.h>

#include "../../../../libraries/org.solibre.file-chooser/tests/support/chooser_rig.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "run_text_editor.h"

namespace solibre::texteditor::testing {

inline const std::string kBundle =
    "/system/current/applications/text-editor.app";
inline const std::string kNotes =
    solibre::filechooser::testing::kHome + "/documents/notes.txt";

/// Text Editor over a worker, fake files and folders, with the lines it says.
struct TextRig : solibre::filechooser::testing::ChooserAppRig {
  TextRig() : ChooserAppRig(kBundle) {}

  /// Runs it, expecting the run to end with `wanted` (1 when the connection
  /// ends in order, 0 after a quit), nothing the worker rejected, and no line
  /// said.
  void GoCleanly(int wanted = 1) { GoCleanlyWith(Starter(), wanted); }

 private:
  // jscpd:ignore-start (each app's run takes the rig's fakes as its own
  // arguments, so the two starters read alike)
  std::function<int(const solibre::toolkit::Say &)> Starter() {
    return [this](const solibre::toolkit::Say &say) {
      const auto choosers = solibre::appframework::MakeFileChoosers(
          joined.application, folders, solibre::filechooser::testing::kHome,
          solibre::appframework::Pins(pins_));
      return RunTextEditor(
          joined.application, files, *choosers,
          {.name = "sidebar", .descriptor = -1, .dispatch = {}},
          solibre::memory::HeapMemory(), say);
    };
  }
  // jscpd:ignore-end

  solibre::filechooser::testing::FakePins pins_;
};

}  // namespace solibre::texteditor::testing

#endif  // TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_TEXT_RIG_H_
