#include "cases.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/paths.h>

#include "core/checks.h"
#include "core/report.h"
#include "core/runner.h"
#include "core/values.h"
#include "sys/child_process.h"
#include "sys/deadline.h"
#include "sys/keymap.h"
#include "sys/libinput_session.h"
#include "sys/output.h"
#include "sys/shaper.h"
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

// libinput's session, opened once before the cases; the three libinput cases
// share it.
using Session = std::expected<std::unique_ptr<LibinputSession>, std::string>;

constexpr std::uint32_t kKeyA = 30;
constexpr std::uint32_t kKeycodeA = 38;  // KEY_A plus xkbcommon's offset of 8

CaseOutcome ListedByLibinputCase(const Session &session) {
  if (!session) {
    return Fail(session.error());
  }
  return CheckDevices((*session)->InitialDevices());
}

CaseOutcome QuirksCase(const Session &session) {
  if (!session) {
    return Fail(session.error());
  }
  return CheckNoLibinputErrors((*session)->ErrorCount());
}

bool IsTestKeyboardAdded(const InputEvent &event) {
  const auto *added = std::get_if<DeviceAdded>(&event);
  return added != nullptr && added->device.name == kTestKeyboardName &&
         added->device.keyboard;
}

bool IsKeyRelease(const InputEvent &event) {
  const auto *key = std::get_if<KeyEvent>(&event);
  return key != nullptr && !key->pressed;
}

bool IsTestKeyboardRemoved(const InputEvent &event) {
  const auto *removed = std::get_if<DeviceRemoved>(&event);
  return removed != nullptr && removed->name == kTestKeyboardName;
}

// Waits until `wanted` holds for an event, noting the key events on the way.
// The wait lasts the timeout.
CaseOutcome WaitFor(LibinputSession &session, std::vector<KeyEvent> &keys,
                    bool (*wanted)(const InputEvent &),
                    std::string_view waiting_for) {
  const Deadline deadline = Deadline::FromNow();
  while (true) {
    const InputEvent event = session.Next(deadline);
    if (std::holds_alternative<Nothing>(event)) {
      return Fail("timed out waiting for " + std::string(waiting_for));
    }
    if (const auto *key = std::get_if<KeyEvent>(&event)) {
      keys.push_back(*key);
    }
    if (wanted(event)) {
      return {};
    }
  }
}

// The test keyboard comes, types a key and goes; the session sees each. The
// keyboard is destroyed whatever happens, with the scope.
CaseOutcome LibinputHotplugCase(const Session &session) {
  if (!session) {
    return Fail(session.error());
  }
  auto keyboard = UinputKeyboard::Create();
  if (!keyboard) {
    return Fail(keyboard.error());
  }
  std::vector<KeyEvent> keys;
  if (auto waited = WaitFor(**session, keys, IsTestKeyboardAdded, "add");
      !waited) {
    return waited;
  }
  if (!(*keyboard)->Tap(kKeyA)) {
    return Fail("cannot write key events");
  }
  if (auto waited = WaitFor(**session, keys, IsKeyRelease, "the key");
      !waited) {
    return waited;
  }
  keyboard->reset();
  if (auto waited = WaitFor(**session, keys, IsTestKeyboardRemoved, "remove");
      !waited) {
    return waited;
  }
  return CheckKeys(keys, kKeyA);
}

CaseOutcome KeymapCase() {
  auto keymap = Keymap::Compile();
  if (!keymap) {
    return Fail(keymap.error());
  }
  const Keysyms keysyms = keymap->LookUp(kKeycodeA);
  return CheckKeysyms(keysyms.plain, keysyms.shifted);
}

// A font file by the bundle and file name the Makefile gives each case font.
struct CaseFont {
  const char *bundle;
  const char *file;
};

constexpr CaseFont kInter{SOLIBRE_GUI_FONT_INTER_BUNDLE,
                          SOLIBRE_GUI_FONT_INTER_FILE};
constexpr CaseFont kArabic{SOLIBRE_GUI_FONT_NOTOSANS_BUNDLE,
                           SOLIBRE_GUI_FONT_NOTOSANS_FILE};
constexpr CaseFont kEmoji{SOLIBRE_GUI_FONT_EMOJI_BUNDLE,
                          SOLIBRE_GUI_FONT_EMOJI_FILE};
constexpr CaseFont kMono{SOLIBRE_GUI_FONT_MONO_BUNDLE,
                         SOLIBRE_GUI_FONT_MONO_FILE};

std::string FontPath(const CaseFont &font) {
  return std::string(SOLIBRE_PATH_SYSTEM_CURRENT_FONTS) + '/' + font.bundle +
         '/' + font.file;
}

// Loads a case font and gives what `judge` makes of its face.
CaseOutcome WithFace(const CaseFont &font,
                     CaseOutcome (*judge)(const Face &face)) {
  const auto face = Face::Load(FontPath(font));
  if (!face) {
    return Fail(face.error());
  }
  return judge(**face);
}

CaseOutcome FreetypeCase() {
  return WithFace(kInter, [](const Face &face) {
    return CheckInk(face.RenderHasInk(U'A'));
  });
}

CaseOutcome KerningCase() {
  return WithFace(kInter, [](const Face &face) {
    return CheckKerning(face.Shape("AV"), face.Shape("A"));
  });
}

// Beh, yeh and teh, and beh alone.
CaseOutcome ArabicCase() {
  return WithFace(kArabic, [](const Face &face) {
    return CheckArabic(face.Shape("\u0628\u064A\u062A"), face.Shape("\u0628"));
  });
}

// Thumbs up and a skin tone modifier.
CaseOutcome EmojiCase() {
  return WithFace(kEmoji, [](const Face &face) {
    return CheckEmoji(face.Shape("\U0001F44D\U0001F3FD"));
  });
}

CaseOutcome MonospaceCase() {
  return WithFace(
      kMono, [](const Face &face) { return CheckMonospace(face.Shape("iW")); });
}

}  // namespace

int RunAllCases() {
  const Session session = LibinputSession::Open();
  const std::array<Case, 12> cases = {{
      {.name = "c++ runtime", .run = RuntimeCase},
      {.name = "libudev lists devices as display", .run = ListedAsDisplayCase},
      {.name = "libudev sees hotplug as display", .run = HotplugAsDisplayCase},
      {.name = "libinput lists devices",
       .run = [&session] { return ListedByLibinputCase(session); }},
      {.name = "libinput loads quirks",
       .run = [&session] { return QuirksCase(session); }},
      {.name = "libinput sees hotplug",
       .run = [&session] { return LibinputHotplugCase(session); }},
      {.name = "xkbcommon maps keys", .run = KeymapCase},
      {.name = "freetype renders", .run = FreetypeCase},
      {.name = "harfbuzz kerns", .run = KerningCase},
      {.name = "harfbuzz joins arabic", .run = ArabicCase},
      {.name = "harfbuzz forms emoji", .run = EmojiCase},
      {.name = "monospace advances", .run = MonospaceCase},
  }};
  return RunCases(cases, PrintLine);
}

}  // namespace solibre::gui_check
