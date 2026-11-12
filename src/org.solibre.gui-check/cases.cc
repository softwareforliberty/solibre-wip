#include "cases.h"

#include <algorithm>
#include <array>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "core/checks.h"
#include "core/report.h"
#include "core/runner.h"
#include "core/values.h"
#include "sys/child_process.h"
#include "sys/deadline.h"
#include "sys/output.h"
#include "sys/udev_probe.h"
#include "sys/uinput_keyboard.h"

namespace solibre::gui_check {
namespace {

CaseOutcome Fail(std::string reason) {
  return std::unexpected(std::move(reason));
}

// The seven the `std::expected` of the c++ runtime case returns.
constexpr int kSeven = 7;

std::expected<int, int> Seven() { return kSeven; }

// formats, sorts, returns through std::expected and joins a thread: the C++
// runtime works.
CaseOutcome RuntimeCase() {
  const std::string formatted = std::format("{:>5}", 42);
  std::array<int, 3> numbers{3, 1, 2};
  std::ranges::sort(numbers);
  int from_thread = 0;
  std::thread worker([&from_thread] { from_thread = kThreadValue; });
  worker.join();
  return CheckRuntime(formatted, numbers, Seven().value_or(0), from_thread);
}

// A child running as display lists the devices; so does the parent.
CaseOutcome ListedAsDisplayCase() {
  auto child = ChildProcess::Start(ReportEventDevices);
  if (!child) {
    return Fail(child.error());
  }
  const auto as_root = ListEventDevices();
  if (!as_root) {
    return Fail(as_root.error());
  }
  const auto lines = child->ReadLines(Deadline::FromNow());
  if (!lines) {
    return Fail(lines.error() + " reading the display listing");
  }
  std::vector<ListedDevice> as_display;
  for (const std::string &line : *lines) {
    auto parsed = ParseListedDevice(line);
    if (!parsed) {
      return Fail(parsed.error());
    }
    as_display.push_back(std::move(*parsed));
  }
  const auto status = child->Wait(Deadline::FromNow());
  if (!status || *status != 0) {
    return Fail("the display listing failed");
  }
  return CheckSameListing(*as_root, as_display);
}

// Reads the watcher's lines until `done` holds for the report. Each wait for a
// line has the timeout of its own.
CaseOutcome ReadUntil(ChildProcess &child, HotplugReport &report,
                      bool (*done)(const HotplugReport &),
                      std::string_view waiting_for) {
  while (!done(report)) {
    const auto line = child.ReadLine(Deadline::FromNow());
    if (!line) {
      return Fail("timed out waiting for " + std::string(waiting_for));
    }
    if (!ApplyHotplugLine(*line, report)) {
      return Fail("unreadable hotplug line");
    }
  }
  return {};
}

bool IsReceiving(const HotplugReport &report) { return report.receiving; }
bool HasAdded(const HotplugReport &report) {
  return !report.added_syspath.empty();
}
bool HasRemoved(const HotplugReport &report) {
  return !report.removed_syspath.empty();
}

// A child running as display watches input hotplug while the parent makes the
// test keyboard and destroys it.
CaseOutcome HotplugAsDisplayCase() {
  auto child = ChildProcess::Start(WatchInputHotplug);
  if (!child) {
    return Fail(child.error());
  }
  HotplugReport report;
  if (auto read = ReadUntil(*child, report, IsReceiving, "receiving"); !read) {
    return read;
  }
  auto keyboard = UinputKeyboard::Create();
  if (!keyboard) {
    return Fail(keyboard.error());
  }
  if (auto read = ReadUntil(*child, report, HasAdded, "add"); !read) {
    return read;
  }
  keyboard->reset();
  if (auto read = ReadUntil(*child, report, HasRemoved, "remove"); !read) {
    return read;
  }
  if (const auto status = child->Wait(Deadline::FromNow());
      !status || *status != 0) {
    return Fail("the watcher failed");
  }
  return CheckHotplugReport(report);
}

}  // namespace

int RunAllCases() {
  const std::array<Case, 3> cases = {{
      {.name = "c++ runtime", .run = RuntimeCase},
      {.name = "libudev lists devices as display", .run = ListedAsDisplayCase},
      {.name = "libudev sees hotplug as display", .run = HotplugAsDisplayCase},
  }};
  return RunCases(cases, PrintLine);
}

}  // namespace solibre::gui_check
