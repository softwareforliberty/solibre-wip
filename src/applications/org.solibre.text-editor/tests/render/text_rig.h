// What Text Editor's whole-run tests share: the app over the real worker, with
// fake files and folders, started as `main` starts it.
#ifndef TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_TEXT_RIG_H_
#define TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_TEXT_RIG_H_

#include <cstdint>
#include <string>
#include <vector>

#include <solibre/toolkit/memory.h>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../org.solibre.files/tests/render/fakes.h"
#include "app_rig.h"
#include "fake_document_files.h"
#include "loopback_platform.h"
#include "run_text_editor.h"

namespace solibre::texteditor::testing {

inline const std::string kBundle =
    "/system/current/applications/text-editor.app";
inline const std::string kIcons = "/system/current/applications/files.app";
inline const std::string kNotes =
    solibre::files::testing::kHome + "/documents/notes.txt";

// jscpd:ignore-start (a document app's rig is another's with its names)
/// Text Editor over a worker, fake files and folders, with the lines it says.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct TextRig : solibre::toolkit::testing::JoinedRig {
  TextRig() : JoinedRig(solibre::toolkit::testing::AppStage(kBundle)) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kIcons, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kIcons, "document", 16, 0xFF9AA0A6);
    folders.Set(solibre::files::testing::kHome, {});
    // The worker settles each turn, and keeps the frames it draws.
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    Worker().KeepFrames();
  }

  /// Runs Text Editor to the end of the connection, and gives its status.
  int Go() {
    status = RunTextEditor(
        joined.application, files, folders, pins, [] {},
        solibre::files::testing::kHome, kIcons, solibre::toolkit::HeapMemory(),
        [this](const std::string &line) { said.push_back(line); });
    return status;
  }

  /// Runs it, expecting the run to end with `wanted` (1 when the connection
  /// ends in order, 0 after a quit), nothing the worker rejected, and no line
  /// said.
  void GoCleanly(int wanted = 1) {
    solibre::testing::Expect(Go() == wanted);
    solibre::testing::Expect(Loop().Rejected().empty());
    solibre::testing::Expect(said.empty());
  }

  solibre::toolkit::testing::FakeFiles files;
  solibre::files::testing::FakeFolders folders;
  solibre::files::testing::FakePins pins;
  std::vector<std::string> said;
  int status = 0;
};
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// jscpd:ignore-end

}  // namespace solibre::texteditor::testing

#endif  // TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_TEXT_RIG_H_
