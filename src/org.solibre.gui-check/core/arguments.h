// gui-check's command line and the uid check (R31, R32).
#ifndef SOLIBRE_GUI_CHECK_CORE_ARGUMENTS_H_
#define SOLIBRE_GUI_CHECK_CORE_ARGUMENTS_H_

#include <expected>
#include <span>
#include <string>
#include <variant>

namespace solibre::gui_check {

/// `gui-check devices`.
struct ListDevices {};

/// `gui-check shape`, with a font file and a text.
struct Shape {
  std::string font;
  std::string text;
};

/// `gui-check` alone: run every case.
struct RunCases {};

using Command = std::variant<ListDevices, Shape, RunCases>;

/// A command line that is none of the above: the usage line for stderr (R32).
struct UsageError {
  std::string message;
};

/// Parses the arguments after the program name.
[[nodiscard]] std::expected<Command, UsageError> ParseArguments(
    std::span<const char *const> arguments);

/// Checks that `command` may run as `uid`: the cases need uid 0 (R31). Gives
/// the message for stderr when it may not.
[[nodiscard]] std::expected<void, std::string> CheckUid(const Command &command,
                                                        unsigned uid);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_CORE_ARGUMENTS_H_
