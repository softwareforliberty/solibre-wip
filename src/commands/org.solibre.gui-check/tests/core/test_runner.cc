// Covers: gui-toolchain R31
//
// The cases run in order, one line each, and the exit status.
#include <array>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/runner.h"
#include "core/values.h"

namespace {

using solibre::gui_check::Case;
using solibre::gui_check::CaseOutcome;
using solibre::gui_check::RunCases;

void TestAllPassing() {
  std::vector<std::string> events;
  const std::array<Case, 2> cases = {{
      {.name = "first",
       .run =
           [&events] {
             events.emplace_back("run first");
             return CaseOutcome();
           }},
      {.name = "second",
       .run =
           [&events] {
             events.emplace_back("run second");
             return CaseOutcome();
           }},
  }};
  const int status = RunCases(
      cases, [&events](std::string_view line) { events.emplace_back(line); });
  CHECK(status == 0);
  const std::vector<std::string> expected = {
      "run first", "gui-check: first: ok", "run second",
      "gui-check: second: ok"};
  CHECK(events == expected);
}

void TestAFailureIsReportedAndTheRestStillRun() {
  std::vector<std::string> lines;
  bool third_ran = false;
  const std::array<Case, 3> cases = {{
      {.name = "a", .run = [] { return CaseOutcome(); }},
      {.name = "b",
       .run = [] { return CaseOutcome(std::unexpected("it broke")); }},
      {.name = "c",
       .run =
           [&third_ran] {
             third_ran = true;
             return CaseOutcome();
           }},
  }};
  const int status = RunCases(
      cases, [&lines](std::string_view line) { lines.emplace_back(line); });
  CHECK(status == 1);
  CHECK(third_ran);
  const std::vector<std::string> expected = {"gui-check: a: ok",
                                             "gui-check: b: failed (it broke)",
                                             "gui-check: c: ok"};
  CHECK(lines == expected);
}

void TestNoCasesPrintNothing() {
  std::vector<std::string> lines;
  const int status = RunCases(
      {}, [&lines](std::string_view line) { lines.emplace_back(line); });
  CHECK(status == 0);
  CHECK(lines.empty());
}

}  // namespace

int main() {
  TestAllPassing();
  TestAFailureIsReportedAndTheRestStillRun();
  TestNoCasesPrintNothing();
  return check_status();
}
