// Parses the command line and checks the user that runs the cases.
#include "arguments.h"

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace solibre::gui_check {
namespace {

constexpr std::string_view kUsage =
    "usage: gui-check [devices | shape <font file> <text>]";
constexpr std::string_view kNeedsUidZero = "gui-check: needs uid 0";
constexpr std::string_view kDevicesWord = "devices";
constexpr std::string_view kShapeWord = "shape";
constexpr std::size_t kShapeArguments = 3;

}  // namespace

std::expected<Command, UsageError> ParseArguments(
    std::span<const char *const> arguments) {
  if (arguments.empty()) {
    return RunCases{};
  }
  const std::string_view word = arguments[0];
  if (word == kDevicesWord && arguments.size() == 1) {
    return ListDevices{};
  }
  if (word == kShapeWord && arguments.size() == kShapeArguments) {
    return Shape{.font = arguments[1], .text = arguments[2]};
  }
  return std::unexpected(UsageError{.message = std::string(kUsage)});
}

std::expected<void, std::string> CheckUid(const Command &command,
                                          unsigned uid) {
  if (std::holds_alternative<RunCases>(command) && uid != 0) {
    return std::unexpected(std::string(kNeedsUidZero));
  }
  return {};
}

}  // namespace solibre::gui_check
