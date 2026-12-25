// What Spreadsheet's whole-run tests share: the app over the real worker, with
// fake files and folders, started as `main` starts it.
#ifndef TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_RIG_H_
#define TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_RIG_H_

#include <cstdint>
#include <functional>
#include <string>

#include <solibre/app-framework/save_and_open.h>
#include <solibre/memory/memory.h>

#include "../../../../libraries/org.solibre.file-chooser/tests/support/chooser_rig.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "run_spreadsheet.h"
#include "sheet_fakes.h"

namespace solibre::spreadsheet::testing {

inline const std::string kBundle =
    "/system/current/applications/spreadsheet.app";
inline const std::string kSums =
    solibre::filechooser::testing::kHome + "/downloads/sums.csv";
inline constexpr std::uint32_t kDownKey = 0xff54;
inline constexpr std::uint32_t kUpKey = 0xff52;
inline constexpr std::uint32_t kF2Key = 0xffbf;

/// Spreadsheet over a worker, fake files and folders, with the lines it says.
struct SheetRig : solibre::filechooser::testing::ChooserAppRig {
  explicit SheetRig(memory::MemoryPort &sheet_memory = memory::HeapMemory(),
                    double scale = 1)
      : ChooserAppRig(kBundle, scale), memory_(&sheet_memory) {}

  /// Runs it, expecting the run to end with `wanted` (1 when the connection
  /// ends in order, 0 after a quit), nothing the worker rejected, and no line
  /// said.
  void GoCleanly(int wanted = 1) { GoCleanlyWith(Starter(), wanted); }

 private:
  // jscpd:ignore-start (each app's run takes the rig's fakes as its own
  // arguments, so the two starters read alike)
  std::function<int(const solibre::toolkit::Say &)> Starter() {
    return [this](const solibre::toolkit::Say &say) {
      // No pinned folder, and no config to watch (descriptor -1).
      const auto choosers = solibre::appframework::MakeFileChoosers(
          joined.application, folders, solibre::filechooser::testing::kHome,
          solibre::appframework::Pins(pins_));
      return RunSpreadsheet(
          joined.application, files, *choosers,
          {.name = "pinned-places", .descriptor = -1, .dispatch = {}}, *memory_,
          say);
    };
  }
  // jscpd:ignore-end

  solibre::filechooser::testing::FakePins pins_;
  memory::MemoryPort *memory_;
};

}  // namespace solibre::spreadsheet::testing

#endif  // TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_RIG_H_
