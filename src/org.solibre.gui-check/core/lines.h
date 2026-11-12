// The lines gui-check prints (gui-check output), and the order and the
// predicate for the devices they list.
#ifndef SOLIBRE_GUI_CHECK_CORE_LINES_H_
#define SOLIBRE_GUI_CHECK_CORE_LINES_H_

#include <string>
#include <string_view>
#include <vector>

#include "values.h"

namespace solibre::gui_check {

/// `<sysname>: <name>: <capabilities>`, the capabilities in the order
/// keyboard, pointer, touch, tablet-tool, tablet-pad, gesture, switch, joined
/// by `,`, or `none`.
[[nodiscard]] std::string DeviceLine(const InputDevice &device);

/// `<glyph id> <cluster> <x advance> <y advance> <x offset> <y offset>`.
[[nodiscard]] std::string GlyphLine(const Glyph &glyph);

/// `gui-check: <case>: ok`, or `gui-check: <case>: failed (<reason>)`.
[[nodiscard]] std::string CaseLine(std::string_view name,
                                   const CaseOutcome &outcome);

/// `text` with each byte below 0x20, and 0x7f, written as `\x` and two
/// lowercase hex digits, so that a device's name or a message cannot drive the
/// terminal or end a line.
[[nodiscard]] std::string Escaped(std::string_view text);

/// `gui-check: libinput: <message>`, the message without its final newline
/// and with control bytes escaped, as in a device line.
[[nodiscard]] std::string LibinputMessageLine(std::string_view message);

/// Whether `sysname` is `event` and then digits: an input event device.
[[nodiscard]] bool IsEventDevice(std::string_view sysname);

/// Sorts devices by the number in their `event<N>` sysname, however long;
/// equal numbers and the devices that aren't event devices, which go last,
/// are ordered by sysname.
void SortByEventNumber(std::vector<InputDevice> &devices);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_CORE_LINES_H_
