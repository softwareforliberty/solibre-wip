// The pass condition of each case, and the waits the cases end on.
#include "checks.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "lines.h"
#include "values.h"

namespace solibre::gui_check {
namespace {

constexpr std::string_view kFormattedExpected = "   42";
constexpr std::array<int, 3> kSortedExpected = {1, 2, 3};
constexpr int kReturnedExpected = 7;
constexpr std::uint32_t kLowerA = 0x61;
constexpr std::uint32_t kUpperA = 0x41;
constexpr std::size_t kPairGlyphs = 2;
constexpr std::size_t kLetterGlyphs = 2;
constexpr std::size_t kSingleGlyph = 1;
constexpr std::size_t kEmojiGlyphs = 1;
constexpr std::size_t kMonospaceGlyphs = 2;
// Each Arabic letter is a mark and a base, so the word is six glyphs; the
// last two are the first letter's, in the visual order HarfBuzz gives.
constexpr std::array<std::uint32_t, 6> kArabicClusters = {4, 4, 2, 2, 0, 0};
constexpr std::size_t kWordInitialBase = 5;
constexpr std::size_t kLetterBase = 1;

CaseOutcome Fail(std::string reason) {
  return std::unexpected(std::move(reason));
}

std::string Count(std::size_t count) { return std::to_string(count); }

bool SameDevice(const ListedDevice &left, const ListedDevice &right) {
  return left.devnode == right.devnode && left.properties == right.properties;
}

bool Pressed(const KeyEvent &event, std::uint32_t key) {
  return event.key == key && event.pressed;
}

bool Released(const KeyEvent &event, std::uint32_t key) {
  return event.key == key && !event.pressed;
}

}  // namespace

CaseOutcome CheckRuntime(std::string_view formatted,
                         std::span<const int> sorted, int returned,
                         int thread_value) {
  if (formatted != kFormattedExpected) {
    return Fail("std::format gave '" + std::string(formatted) + "'");
  }
  if (!std::ranges::equal(sorted, kSortedExpected)) {
    return Fail("std::sort gave the wrong order");
  }
  if (returned != kReturnedExpected) {
    return Fail("std::expected gave " + std::to_string(returned));
  }
  if (thread_value != kThreadValue) {
    return Fail("the thread set " + std::to_string(thread_value));
  }
  return {};
}

CaseOutcome CheckSameListing(std::span<const ListedDevice> as_root,
                             std::span<const ListedDevice> as_display) {
  if (as_root.empty()) {
    return Fail("no event devices listed");
  }
  if (!std::ranges::equal(as_root, as_display, SameDevice)) {
    return Fail("display lists a different set than uid 0");
  }
  return {};
}

bool IsTestKeyboardAdded(const InputEvent &event) {
  const auto *added = std::get_if<DeviceAdded>(&event);
  return added != nullptr && added->device.name == kTestKeyboardName &&
         added->device.keyboard;
}

bool IsTestKeyboardRemoved(const InputEvent &event) {
  const auto *removed = std::get_if<DeviceRemoved>(&event);
  return removed != nullptr && removed->name == kTestKeyboardName;
}

bool IsKeyReleased(const InputEvent &event, std::uint32_t key) {
  const auto *pressed = std::get_if<KeyEvent>(&event);
  return pressed != nullptr && Released(*pressed, key);
}

bool IsReceiving(const HotplugReport &report) { return report.receiving; }

bool HasAdded(const HotplugReport &report) {
  return !report.added_syspath.empty();
}

bool HasRemoved(const HotplugReport &report) {
  return !report.removed_syspath.empty();
}

CaseOutcome CheckHotplugReport(const HotplugReport &report) {
  if (!report.receiving) {
    return Fail("monitor never started receiving");
  }
  if (report.added_syspath.empty()) {
    return Fail("no add event");
  }
  if (report.added_parent_name != kTestKeyboardName) {
    return Fail("add event is for '" + Escaped(report.added_parent_name) + "'");
  }
  if (!report.added_is_keyboard) {
    return Fail("added device is not ID_INPUT_KEYBOARD");
  }
  if (report.removed_syspath != report.added_syspath) {
    return Fail("no remove event for the added device");
  }
  return {};
}

CaseOutcome CheckDevices(std::span<const InputDevice> devices) {
  if (!std::ranges::any_of(devices, &InputDevice::keyboard)) {
    return Fail("no keyboard added");
  }
  if (!std::ranges::any_of(devices, &InputDevice::pointer)) {
    return Fail("no pointer added");
  }
  return {};
}

CaseOutcome CheckNoLibinputErrors(int error_count) {
  if (error_count != 0) {
    return Fail(std::to_string(error_count) + " libinput errors logged");
  }
  return {};
}

CaseOutcome CheckKeys(std::span<const KeyEvent> events, std::uint32_t key) {
  const auto press = std::ranges::find_if(
      events, [key](const KeyEvent &event) { return Pressed(event, key); });
  if (press == events.end()) {
    return Fail("key " + std::to_string(key) + " never pressed");
  }
  const std::span<const KeyEvent> after(press, events.end());
  if (!std::ranges::any_of(after, [key](const KeyEvent &event) {
        return Released(event, key);
      })) {
    return Fail("key " + std::to_string(key) + " never released");
  }
  return {};
}

CaseOutcome CheckKeysyms(std::uint32_t plain, std::uint32_t shifted) {
  if (plain != kLowerA) {
    return Fail("keycode 38 gave keysym " + std::to_string(plain));
  }
  if (shifted != kUpperA) {
    return Fail("keycode 38 with Shift gave keysym " + std::to_string(shifted));
  }
  return {};
}

CaseOutcome CheckInk(bool has_ink) {
  if (!has_ink) {
    return Fail("bitmap is empty");
  }
  return {};
}

CaseOutcome CheckKerning(std::span<const Glyph> pair,
                         std::span<const Glyph> single) {
  if (pair.size() != kPairGlyphs) {
    return Fail("expected " + Count(kPairGlyphs) + " glyphs for AV, got " +
                Count(pair.size()));
  }
  if (single.size() != kSingleGlyph) {
    return Fail("expected " + Count(kSingleGlyph) + " glyph for A, got " +
                Count(single.size()));
  }
  if (pair[0].x_advance >= single[0].x_advance) {
    return Fail("A does not advance less before V");
  }
  return {};
}

CaseOutcome CheckArabic(std::span<const Glyph> word,
                        std::span<const Glyph> letter) {
  if (letter.size() != kLetterGlyphs) {
    return Fail("expected " + Count(kLetterGlyphs) +
                " glyphs for the isolated letter, got " + Count(letter.size()));
  }
  if (word.size() != kArabicClusters.size()) {
    return Fail("expected " + Count(kArabicClusters.size()) + " glyphs, got " +
                Count(word.size()));
  }
  const auto [wrong, expected] =
      std::ranges::mismatch(word, kArabicClusters, {}, &Glyph::cluster);
  if (wrong != word.end()) {
    return Fail("glyph " +
                Count(static_cast<std::size_t>(wrong - word.begin())) +
                " has cluster " + std::to_string(wrong->cluster));
  }
  if (word[kWordInitialBase].id == letter[kLetterBase].id) {
    return Fail("the initial form equals the isolated letter");
  }
  return {};
}

CaseOutcome CheckEmoji(std::span<const Glyph> glyphs) {
  if (glyphs.size() != kEmojiGlyphs) {
    return Fail("expected " + Count(kEmojiGlyphs) + " glyph, got " +
                Count(glyphs.size()));
  }
  if (glyphs[0].cluster != 0 || glyphs[0].id == 0) {
    return Fail("the sequence did not form one glyph");
  }
  return {};
}

CaseOutcome CheckMonospace(std::span<const Glyph> glyphs) {
  if (glyphs.size() != kMonospaceGlyphs) {
    return Fail("expected " + Count(kMonospaceGlyphs) + " glyphs, got " +
                Count(glyphs.size()));
  }
  if (glyphs[0].x_advance == 0 || glyphs[0].x_advance != glyphs[1].x_advance) {
    return Fail("advances differ");
  }
  return {};
}

}  // namespace solibre::gui_check
