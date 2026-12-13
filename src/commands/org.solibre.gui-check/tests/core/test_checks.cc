// Covers: gui-toolchain R28, R31
//
// The pass condition of each case over plain values, and the reason for the
// first condition that fails.
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/checks.h"
#include "core/values.h"

namespace {

using solibre::gui_check::CaseOutcome;
using solibre::gui_check::CheckArabic;
using solibre::gui_check::CheckDevices;
using solibre::gui_check::CheckEmoji;
using solibre::gui_check::CheckHotplugReport;
using solibre::gui_check::CheckInk;
using solibre::gui_check::CheckKerning;
using solibre::gui_check::CheckKeys;
using solibre::gui_check::CheckKeysyms;
using solibre::gui_check::CheckMonospace;
using solibre::gui_check::CheckNoLibinputErrors;
using solibre::gui_check::CheckRuntime;
using solibre::gui_check::CheckSameListing;
using solibre::gui_check::DeviceAdded;
using solibre::gui_check::DeviceRemoved;
using solibre::gui_check::Glyph;
using solibre::gui_check::HasAdded;
using solibre::gui_check::HasRemoved;
using solibre::gui_check::HotplugReport;
using solibre::gui_check::InputDevice;
using solibre::gui_check::InputEvent;
using solibre::gui_check::IsKeyReleased;
using solibre::gui_check::IsReceiving;
using solibre::gui_check::IsTestKeyboardAdded;
using solibre::gui_check::IsTestKeyboardRemoved;
using solibre::gui_check::KeyEvent;
using solibre::gui_check::kTestKeyboardName;
using solibre::gui_check::kThreadValue;
using solibre::gui_check::ListedDevice;
using solibre::gui_check::Nothing;

constexpr std::int32_t kAdvance = 100;

// "ok", or the reason the case failed.
std::string Reason(const CaseOutcome &outcome) {
  return outcome ? "ok" : outcome.error();
}

Glyph Advancing(std::int32_t advance) {
  return Glyph{.id = 1, .cluster = 0, .x_advance = advance};
}

Glyph At(std::uint32_t id, std::uint32_t cluster) {
  return Glyph{.id = id, .cluster = cluster, .x_advance = kAdvance};
}

void TestRuntime() {
  const std::array<int, 3> sorted = {1, 2, 3};
  const std::array<int, 3> unsorted = {3, 1, 2};
  CHECK(Reason(CheckRuntime("   42", sorted, 7, kThreadValue)) == "ok");
  CHECK(Reason(CheckRuntime("42", sorted, 7, kThreadValue)) ==
        "std::format gave '42'");
  CHECK(Reason(CheckRuntime("   42", unsorted, 7, kThreadValue)) ==
        "std::sort gave the wrong order");
  CHECK(Reason(CheckRuntime("   42", sorted, 6, kThreadValue)) ==
        "std::expected gave 6");
  CHECK(Reason(CheckRuntime("   42", sorted, 7, 0)) == "the thread set 0");
}

void TestSameListing() {
  const ListedDevice keyboard{.devnode = "/dev/input/event0",
                              .properties = {"ID_INPUT=1", "ID_INPUT_KEY=1"}};
  const ListedDevice mouse{.devnode = "/dev/input/event1",
                           .properties = {"ID_INPUT=1"}};
  const ListedDevice other_node{.devnode = "/dev/input/event9",
                                .properties = {"ID_INPUT=1"}};
  const ListedDevice other_props{.devnode = "/dev/input/event1",
                                 .properties = {"ID_INPUT=1", "X=1"}};
  const std::vector<ListedDevice> both = {keyboard, mouse};
  const std::vector<ListedDevice> none;
  CHECK(Reason(CheckSameListing(both, both)) == "ok");
  CHECK(Reason(CheckSameListing(none, none)) == "no event devices listed");
  CHECK(Reason(CheckSameListing(both, none)) ==
        "display lists a different set than uid 0");
  CHECK(Reason(CheckSameListing(both, std::vector{keyboard})) ==
        "display lists a different set than uid 0");
  CHECK(Reason(CheckSameListing(both, std::vector{keyboard, other_node})) ==
        "display lists a different set than uid 0");
  CHECK(Reason(CheckSameListing(both, std::vector{keyboard, other_props})) ==
        "display lists a different set than uid 0");
}

HotplugReport GoodReport() {
  return HotplugReport{
      .receiving = true,
      .added_syspath = "/virtual/kernel/input/input9/event9",
      .added_parent_name = std::string(kTestKeyboardName),
      .added_is_keyboard = true,
      .removed_syspath = "/virtual/kernel/input/input9/event9"};
}

void TestHotplugReport() {
  CHECK(Reason(CheckHotplugReport(GoodReport())) == "ok");
  HotplugReport report = GoodReport();
  report.receiving = false;
  CHECK(Reason(CheckHotplugReport(report)) ==
        "monitor never started receiving");
  report = GoodReport();
  report.added_syspath.clear();
  CHECK(Reason(CheckHotplugReport(report)) == "no add event");
  report = GoodReport();
  report.added_parent_name = "other";
  CHECK(Reason(CheckHotplugReport(report)) == "add event is for 'other'");
  report = GoodReport();
  report.added_is_keyboard = false;
  CHECK(Reason(CheckHotplugReport(report)) ==
        "added device is not ID_INPUT_KEYBOARD");
  report = GoodReport();
  report.removed_syspath.clear();
  CHECK(Reason(CheckHotplugReport(report)) ==
        "no remove event for the added device");
  report = GoodReport();
  report.removed_syspath = "/virtual/kernel/input/input8/event8";
  CHECK(Reason(CheckHotplugReport(report)) ==
        "no remove event for the added device");
}

void TestDevices() {
  InputDevice keyboard;
  keyboard.keyboard = true;
  InputDevice pointer;
  pointer.pointer = true;
  CHECK(Reason(CheckDevices(std::vector{keyboard, pointer})) == "ok");
  CHECK(Reason(CheckDevices(std::vector{pointer, keyboard})) == "ok");
  CHECK(Reason(CheckDevices(std::vector{pointer})) == "no keyboard added");
  CHECK(Reason(CheckDevices(std::vector{keyboard})) == "no pointer added");
  CHECK(Reason(CheckDevices({})) == "no keyboard added");
}

void TestNoLibinputErrors() {
  CHECK(Reason(CheckNoLibinputErrors(0)) == "ok");
  CHECK(Reason(CheckNoLibinputErrors(2)) == "2 libinput errors logged");
}

void TestKeys() {
  constexpr std::uint32_t kKeyA = 30;
  const KeyEvent down{.key = kKeyA, .pressed = true};
  const KeyEvent up{.key = kKeyA, .pressed = false};
  const KeyEvent other_down{.key = 31, .pressed = true};
  const KeyEvent other_up{.key = 31, .pressed = false};
  CHECK(Reason(CheckKeys(std::vector{down, up}, kKeyA)) == "ok");
  CHECK(Reason(CheckKeys(std::vector{other_down, down, other_up, up}, kKeyA)) ==
        "ok");
  CHECK(Reason(CheckKeys({}, kKeyA)) == "key 30 never pressed");
  CHECK(Reason(CheckKeys(std::vector{other_down, other_up}, kKeyA)) ==
        "key 30 never pressed");
  CHECK(Reason(CheckKeys(std::vector{up}, kKeyA)) == "key 30 never pressed");
  CHECK(Reason(CheckKeys(std::vector{down}, kKeyA)) == "key 30 never released");
  CHECK(Reason(CheckKeys(std::vector{up, down}, kKeyA)) ==
        "key 30 never released");
}

void TestKeysyms() {
  CHECK(Reason(CheckKeysyms(0x61, 0x41)) == "ok");
  CHECK(Reason(CheckKeysyms(0x62, 0x41)) == "keycode 38 gave keysym 98");
  CHECK(Reason(CheckKeysyms(0x61, 0x61)) ==
        "keycode 38 with Shift gave keysym 97");
}

void TestInk() {
  CHECK(Reason(CheckInk(true)) == "ok");
  CHECK(Reason(CheckInk(false)) == "bitmap is empty");
}

void TestKerning() {
  const std::array<Glyph, 2> pair = {Advancing(500), Advancing(600)};
  const std::array<Glyph, 2> same_pair = {Advancing(700), Advancing(600)};
  const std::array<Glyph, 1> single = {Advancing(700)};
  const std::array<Glyph, 0> none = {};
  CHECK(Reason(CheckKerning(pair, single)) == "ok");
  CHECK(Reason(CheckKerning(same_pair, single)) ==
        "A does not advance less before V");
  CHECK(Reason(CheckKerning(single, single)) ==
        "expected 2 glyphs for AV, got 1");
  CHECK(Reason(CheckKerning(pair, none)) == "expected 1 glyph for A, got 0");
  CHECK(Reason(CheckKerning(none, none)) == "expected 2 glyphs for AV, got 0");
}

void TestArabic() {
  // Each letter is a mark and a base, and the word's last two glyphs are the
  // first letter's (HarfBuzz lists right-to-left text in visual order).
  const std::array<Glyph, 6> word = {At(10, 4), At(11, 4), At(12, 2),
                                     At(13, 2), At(14, 0), At(15, 0)};
  const std::array<Glyph, 2> letter = {At(20, 0), At(21, 0)};
  CHECK(Reason(CheckArabic(word, letter)) == "ok");

  const std::array<Glyph, 2> same_base = {At(20, 0), At(15, 0)};
  CHECK(Reason(CheckArabic(word, same_base)) ==
        "the initial form equals the isolated letter");

  const std::array<Glyph, 1> one_letter = {At(20, 0)};
  const std::array<Glyph, 3> three_letters = {At(20, 0), At(21, 0), At(22, 0)};
  const std::array<Glyph, 0> none = {};
  // The isolated letter's count is judged first, before the word is read.
  CHECK(Reason(CheckArabic(word, one_letter)) ==
        "expected 2 glyphs for the isolated letter, got 1");
  CHECK(Reason(CheckArabic(none, three_letters)) ==
        "expected 2 glyphs for the isolated letter, got 3");

  const std::array<Glyph, 3> short_word = {At(10, 4), At(12, 2), At(14, 0)};
  CHECK(Reason(CheckArabic(short_word, letter)) == "expected 6 glyphs, got 3");

  auto clusters = word;
  clusters[3].cluster = 3;
  CHECK(Reason(CheckArabic(clusters, letter)) == "glyph 3 has cluster 3");
}

InputEvent Added(const std::string &name, bool keyboard) {
  InputDevice device;
  device.name = name;
  device.keyboard = keyboard;
  return DeviceAdded{device};
}

void TestTheTestKeyboardIsRecognised() {
  CHECK(IsTestKeyboardAdded(Added(std::string(kTestKeyboardName), true)));
  CHECK(!IsTestKeyboardAdded(Added(std::string(kTestKeyboardName), false)));
  CHECK(!IsTestKeyboardAdded(Added("AT Translated Set 2 keyboard", true)));
  CHECK(!IsTestKeyboardAdded(DeviceRemoved{std::string(kTestKeyboardName)}));
  CHECK(!IsTestKeyboardAdded(Nothing{}));
  CHECK(IsTestKeyboardRemoved(DeviceRemoved{std::string(kTestKeyboardName)}));
  CHECK(!IsTestKeyboardRemoved(DeviceRemoved{"another keyboard"}));
  CHECK(!IsTestKeyboardRemoved(Added(std::string(kTestKeyboardName), true)));
}

void TestOnlyTheReleaseOfTheWantedKeyEndsTheWait() {
  constexpr std::uint32_t kKeyA = 30;
  constexpr std::uint32_t kKeyB = 48;
  CHECK(IsKeyReleased(KeyEvent{.key = kKeyA, .pressed = false}, kKeyA));
  CHECK(!IsKeyReleased(KeyEvent{.key = kKeyA, .pressed = true}, kKeyA));
  // A key of the machine's own keyboard, released meanwhile, is not it.
  CHECK(!IsKeyReleased(KeyEvent{.key = kKeyB, .pressed = false}, kKeyA));
  CHECK(!IsKeyReleased(Nothing{}, kKeyA));
  CHECK(!IsKeyReleased(DeviceRemoved{"x"}, kKeyA));
}

void TestAFreshReportHasReportedNothing() {
  const HotplugReport report;
  CHECK(!IsReceiving(report));
  CHECK(!HasAdded(report));
  CHECK(!HasRemoved(report));
}

void TestEachPartOfTheReportIsToldApart() {
  HotplugReport receiving;
  receiving.receiving = true;
  CHECK(IsReceiving(receiving));
  CHECK(!HasAdded(receiving));
  HotplugReport added;
  added.added_syspath = "/s/event9";
  CHECK(HasAdded(added));
  CHECK(!HasRemoved(added));
  HotplugReport removed;
  removed.removed_syspath = "/s/event9";
  CHECK(HasRemoved(removed));
  CHECK(!IsReceiving(removed));
}

void TestAHotplugNameIsEscapedInTheReason() {
  const HotplugReport report = {.receiving = true,
                                .added_syspath = "/s/event9",
                                .added_parent_name = "evil\x1b[2J\nname",
                                .added_is_keyboard = true,
                                .removed_syspath = "/s/event9"};
  CHECK(Reason(CheckHotplugReport(report)) ==
        "add event is for 'evil\\x1b[2J\\x0aname'");
}

void TestEmoji() {
  const std::array<Glyph, 1> one = {At(5, 0)};
  const std::array<Glyph, 1> notdef = {At(0, 0)};
  const std::array<Glyph, 1> later = {At(5, 4)};
  const std::array<Glyph, 2> two = {At(5, 0), At(6, 0)};
  CHECK(Reason(CheckEmoji(one)) == "ok");
  CHECK(Reason(CheckEmoji(two)) == "expected 1 glyph, got 2");
  CHECK(Reason(CheckEmoji(notdef)) == "the sequence did not form one glyph");
  CHECK(Reason(CheckEmoji(later)) == "the sequence did not form one glyph");
}

void TestMonospace() {
  const std::array<Glyph, 2> same = {Advancing(600), Advancing(600)};
  const std::array<Glyph, 2> differ = {Advancing(600), Advancing(300)};
  const std::array<Glyph, 2> zero = {Advancing(0), Advancing(0)};
  const std::array<Glyph, 1> one = {Advancing(600)};
  CHECK(Reason(CheckMonospace(same)) == "ok");
  CHECK(Reason(CheckMonospace(differ)) == "advances differ");
  CHECK(Reason(CheckMonospace(zero)) == "advances differ");
  CHECK(Reason(CheckMonospace(one)) == "expected 2 glyphs, got 1");
}

}  // namespace

int main() {
  TestRuntime();
  TestSameListing();
  TestHotplugReport();
  TestDevices();
  TestNoLibinputErrors();
  TestKeys();
  TestKeysyms();
  TestInk();
  TestKerning();
  TestArabic();
  TestEmoji();
  TestMonospace();
  TestTheTestKeyboardIsRecognised();
  TestOnlyTheReleaseOfTheWantedKeyEndsTheWait();
  TestAFreshReportHasReportedNothing();
  TestEachPartOfTheReportIsToldApart();
  TestAHotplugNameIsEscapedInTheReason();
  return check_status();
}
