// The typed values of the toolkit's calls as the app interface takes them
// (toolkit-demo R51, R56): each is checked against its range, so a call that
// would send what the worker rejects is refused first, and written as the
// text the worker parses. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_VALUES_H_
#define SOLIBRE_TOOLKIT_CORE_VALUES_H_

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

/// An integer the app interface takes, each with its own range.
enum class Quantity : std::uint8_t {
  /// A position or a size: 0 to 8,192 units.
  kCoordinate,
  /// A grow or shrink factor: 0 to 1,000.
  kFactor,
  /// An opacity: 0 to 255.
  kOpacity,
  /// A border's width: 0 to 64 units.
  kBorderWidth,
  /// A label's most lines: 0 (any number) to 1,000.
  kMaxLines,
  /// A field's most code points: 1 to 1,024.
  kMaxLength,
  /// A list's row height: 1 to 1,024 units.
  kRowHeight,
  /// A list's row count: 0 to 1,000,000.
  kRowCount,
  /// How often an animation repeats: 0 to 1,000.
  kRepeat,
};

/// `value` itself, or `Error::kOutOfRange` when it is outside the range of
/// the `quantity`.
[[nodiscard]] std::expected<int, Error> Checked(Quantity quantity, int value);

/// A width, height or maximum as the interface takes it: -1 for `auto` (and,
/// for a maximum, for none), else units from 0 to 8,192.
[[nodiscard]] std::expected<std::int32_t, Error> LengthWire(
    const Length &length);

/// An offset as a decimal in units, or as `<p>%`, in the offset's range.
[[nodiscard]] std::expected<std::string, Error> OffsetWire(Offset offset);

/// A spacing or radius as a role or token, or as units from 0 to 1,000.
[[nodiscard]] std::expected<std::string, Error> MetricWire(
    const Metric &metric);

/// A duration as a role or token, or as milliseconds from 0 to 10,000.
[[nodiscard]] std::expected<std::string, Error> DurationWire(
    const Duration &duration);

/// A colour, role, token or font name of at most 64 bytes, as it is.
[[nodiscard]] std::expected<std::string, Error> NameWire(std::string_view name);

/// The value at an end of an animation of `property`, as the interface takes
/// it; the keyframe must be of the property's kind.
[[nodiscard]] std::expected<std::string, Error> KeyframeWire(
    Property property, const Keyframe &keyframe);

/// `text` as an accessibility label: cut at the last code point that ends
/// within 256 bytes.
[[nodiscard]] std::string LabelFor(std::string_view text);

/// The interface's value of each public enumeration.
[[nodiscard]] display::protocol::app::Justify ToWire(Justify justify);
[[nodiscard]] display::protocol::app::Align ToWire(Align align);
[[nodiscard]] display::protocol::app::AlignSelf ToWire(AlignSelf align);
[[nodiscard]] display::protocol::app::TextAlign ToWire(TextAlign align);
[[nodiscard]] display::protocol::app::TextWrap ToWire(Wrap wrap);
[[nodiscard]] display::protocol::app::Overflow ToWire(Overflow overflow);
[[nodiscard]] display::protocol::app::Easing ToWire(Easing easing);
[[nodiscard]] display::protocol::app::Property ToWire(Property property);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_VALUES_H_
