// gui-check: lists the input devices libinput sees, shapes text with
// HarfBuzz through FreeType, and runs the cases the smoke test checks.
#include <cstddef>
#include <span>
#include <variant>

#include "cases.h"
#include "commands.h"
#include "core/arguments.h"
#include "sys/child_process.h"
#include "sys/output.h"

namespace {

using solibre::gui_check::ListDevices;
using solibre::gui_check::RunCases;
using solibre::gui_check::Shape;

// A command line that is not one of the three is status 2 (R32); a command
// that may not run as this uid is status 1 (R31).
constexpr int kUsageStatus = 2;
constexpr int kNotAllowedStatus = 1;

// Runs the command that was asked for, and gives its exit status.
struct Dispatch {
  int operator()(const ListDevices & /*command*/) const {
    return solibre::gui_check::RunDevices();
  }
  int operator()(const Shape &command) const {
    return solibre::gui_check::RunShape(command);
  }
  int operator()(const RunCases & /*command*/) const {
    return solibre::gui_check::RunAllCases();
  }
};

}  // namespace

int main(int argc, char **argv) {
  const std::span<char *const> all(argv, static_cast<std::size_t>(argc));
  const std::span<const char *const> arguments(all.empty() ? all
                                                           : all.subspan(1));
  const auto command = solibre::gui_check::ParseArguments(arguments);
  if (!command) {
    solibre::gui_check::PrintError(command.error().message);
    return kUsageStatus;
  }
  if (const auto allowed = solibre::gui_check::CheckUid(
          *command, solibre::gui_check::CurrentUid());
      !allowed) {
    solibre::gui_check::PrintError(allowed.error());
    return kNotAllowedStatus;
  }
  return std::visit(Dispatch{}, *command);
}
