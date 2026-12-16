// What Spreadsheet's whole-run tests share: the app over the real worker, with
// fake files and folders, started as `main` starts it.
#ifndef TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_RIG_H_
#define TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_RIG_H_

#include <string>
#include <vector>

#include <solibre/toolkit/memory.h>

#include "../../../../../tests/support/cxx/expect.h"
#include "app_rig.h"
#include "fakes.h"
#include "loopback_platform.h"
#include "run_spreadsheet.h"
#include "sheet_fakes.h"

namespace solibre::spreadsheet::testing {

inline const std::string kBundle =
    "/system/current/applications/spreadsheet.app";
inline const std::string kIcons = "/system/current/applications/files.app";
inline const std::string kSums =
    solibre::files::testing::kHome + "/downloads/sums.csv";
inline constexpr std::uint32_t kDownKey = 0xff54;
inline constexpr std::uint32_t kUpKey = 0xff52;
inline constexpr std::uint32_t kF2Key = 0xffbf;

/// Spreadsheet over a worker, fake files and folders, with the lines it says.
// The numbers are the icons' sizes and colors.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct SheetRig : solibre::toolkit::testing::JoinedRig {
  explicit SheetRig(toolkit::MemoryPort &sheet_memory = toolkit::HeapMemory(),
                    double scale = 1)
      : JoinedRig(solibre::toolkit::testing::AppStage(kBundle, scale)),
        memory(&sheet_memory) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kIcons, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kIcons, "document", 16, 0xFF9AA0A6);
    folders.Set(solibre::files::testing::kHome, {});
    solibre::toolkit::testing::KeepFrames(*this);
  }

  /// Runs Spreadsheet to the end of the connection, and gives its status.
  int Go() {
    status = RunSpreadsheet(
        joined.application, files, folders, clock,
        solibre::files::testing::kHome, kIcons, *memory,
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

  FakeFiles files;
  solibre::files::testing::FakeFolders folders;
  solibre::files::testing::FakeClock clock;
  toolkit::MemoryPort *memory;
  std::vector<std::string> said;
  int status = 0;
};
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::spreadsheet::testing

#endif  // TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_RIG_H_
