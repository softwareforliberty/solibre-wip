// Covers: gui-toolchain R31, R32
//
// The command line and the uid check.
#include <array>
#include <span>
#include <string>
#include <string_view>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "core/arguments.h"

namespace {

using solibre::gui_check::CheckUid;
using solibre::gui_check::Command;
using solibre::gui_check::ListDevices;
using solibre::gui_check::ParseArguments;
using solibre::gui_check::RunCases;
using solibre::gui_check::Shape;

constexpr std::string_view kUsage =
    "usage: gui-check [devices | shape <font file> <text>]";

void TestNoArgumentsRunsTheCases() {
  const auto command = ParseArguments({});
  CHECK(command.has_value());
  CHECK(std::holds_alternative<RunCases>(*command));
}

void TestDevices() {
  const std::array<const char *, 1> arguments = {"devices"};
  const auto command = ParseArguments(arguments);
  CHECK(command.has_value());
  CHECK(std::holds_alternative<ListDevices>(*command));
}

void TestShapeKeepsItsFontAndText() {
  const std::array<const char *, 3> arguments = {"shape", "inter.ttf", "AV"};
  const auto command = ParseArguments(arguments);
  CHECK(command.has_value());
  const auto *shape = std::get_if<Shape>(&*command);
  CHECK(shape != nullptr);
  if (shape != nullptr) {
    CHECK(shape->font == "inter.ttf");
    CHECK(shape->text == "AV");
  }
}

void TestShapeTakesEmptyText() {
  const std::array<const char *, 3> arguments = {"shape", "inter.ttf", ""};
  const auto command = ParseArguments(arguments);
  CHECK(command.has_value());
  CHECK(std::holds_alternative<Shape>(*command));
}

void ExpectUsage(std::span<const char *const> arguments) {
  const auto command = ParseArguments(arguments);
  CHECK(!command.has_value());
  if (!command.has_value()) {
    CHECK(command.error().message == kUsage);
  }
}

void TestAnyOtherArgumentsAreAUsageError() {
  const std::array<const char *, 1> unknown = {"bogus"};
  const std::array<const char *, 2> devices_extra = {"devices", "now"};
  const std::array<const char *, 1> shape_alone = {"shape"};
  const std::array<const char *, 2> shape_no_text = {"shape", "f"};
  const std::array<const char *, 4> shape_extra = {"shape", "f", "t", "u"};
  const std::array<const char *, 1> empty_word = {""};
  ExpectUsage(unknown);
  ExpectUsage(devices_extra);
  ExpectUsage(shape_alone);
  ExpectUsage(shape_no_text);
  ExpectUsage(shape_extra);
  ExpectUsage(empty_word);
}

void TestOnlyTheCasesNeedUidZero() {
  const Command cases = RunCases{};
  const Command devices = ListDevices{};
  const Command shape = Shape{.font = "f", .text = "t"};
  CHECK(CheckUid(cases, 0).has_value());
  CHECK(CheckUid(devices, 100).has_value());
  CHECK(CheckUid(shape, 100).has_value());
  const auto refused = CheckUid(cases, 100);
  CHECK(!refused.has_value());
  if (!refused.has_value()) {
    CHECK(refused.error() == "gui-check: needs uid 0");
  }
  CHECK(!CheckUid(cases, 1).has_value());
}

}  // namespace

int main() {
  TestNoArgumentsRunsTheCases();
  TestDevices();
  TestShapeKeepsItsFontAndText();
  TestShapeTakesEmptyText();
  TestAnyOtherArgumentsAreAUsageError();
  TestOnlyTheCasesNeedUidZero();
  return check_status();
}
