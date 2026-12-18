// What the whole-run tests of the document apps share (toolkit-parts R75): an
// app over the real worker, with fake files and folders and the Save and Open
// windows' icons, started as `main` starts it. An app's rig adds its own run.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_DOCUMENT_APP_RIG_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_DOCUMENT_APP_RIG_H_

#include <functional>
#include <string>
#include <vector>

#include <solibre/toolkit/run.h>

#include "../../../../../tests/support/cxx/expect.h"
#include "app_rig.h"
#include "fake_document_files.h"
#include "fakes.h"
#include "loopback_platform.h"

namespace solibre::files::testing {

/// The bundle whose icons the Save and Open windows show.
inline const std::string kIconsBundle =
    "/system/current/applications/files.app";

/// A document app over a worker, fake files and folders, with the lines it
/// says.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct DocumentAppRig : solibre::toolkit::testing::JoinedRig {
  /// An app started from `bundle`, on a display of `scale`.
  explicit DocumentAppRig(const std::string &bundle, double scale = 1)
      : JoinedRig(solibre::toolkit::testing::AppStage(bundle, scale)) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kIconsBundle, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kIconsBundle, "document", 16, 0xFF9AA0A6);
    folders.Set(kHome, {});
    solibre::toolkit::testing::KeepFrames(*this);
  }

  /// Runs the app, given what it does with the line sink, to the end of the
  /// connection, and gives its status.
  int GoWith(const std::function<int(const solibre::toolkit::Say &)> &run) {
    status = run([this](const std::string &line) { said.push_back(line); });
    return status;
  }

  /// Runs it, expecting the run to end with `wanted` (1 when the connection
  /// ends in order, 0 after a quit), nothing the worker rejected, and no line
  /// said.
  void GoCleanlyWith(
      const std::function<int(const solibre::toolkit::Say &)> &run,
      int wanted) {
    solibre::testing::Expect(GoWith(run) == wanted);
    solibre::testing::Expect(Loop().Rejected().empty());
    solibre::testing::Expect(said.empty());
  }

  solibre::toolkit::testing::FakeFiles files;
  FakeFolders folders;
  std::vector<std::string> said;
  int status = 0;
};
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::files::testing

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_DOCUMENT_APP_RIG_H_
