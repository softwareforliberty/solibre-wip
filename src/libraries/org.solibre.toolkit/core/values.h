// The typed values of the toolkit's calls as the app interface takes them
// (toolkit-demo R51, R56): each is checked against its range, so a call that
// would send what the worker rejects is refused first, and written as the
// text the worker parses. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_VALUES_H_
#define SOLIBRE_TOOLKIT_CORE_VALUES_H_

#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

/// `text`, or none when it is empty: the interface says "none" by an empty
/// text where the toolkit's values say it with an optional (R37).
[[nodiscard]] inline std::optional<std::string> NoneIfEmpty(
    const std::string &text) {
  if (text.empty()) {
    return std::nullopt;
  }
  return text;
}

/// What the worker sent of the app's About values (R31), each empty text as
/// none.
[[nodiscard]] inline AboutValues AboutOf(
    const display::protocol::app::AboutValues &sent) {
  return AboutValues{.name = sent.name,
                     .id = sent.id,
                     .icon = NoneIfEmpty(sent.icon),
                     .version = NoneIfEmpty(sent.version),
                     .build = NoneIfEmpty(sent.build),
                     .developer = NoneIfEmpty(sent.developer),
                     .summary = NoneIfEmpty(sent.summary),
                     .copyright = NoneIfEmpty(sent.copyright),
                     .website = NoneIfEmpty(sent.website),
                     .support = NoneIfEmpty(sent.support),
                     .issues = NoneIfEmpty(sent.issues),
                     .license = NoneIfEmpty(sent.license),
                     .credits = NoneIfEmpty(sent.credits)};
}

/// An opacity's range: the byte it is sent in, 0 to 255, which the interface
/// gives no bounds of its own.
inline constexpr display::protocol::app::Bounds kOpacityBounds{
    .min = 0,
    .max = std::numeric_limits<
        decltype(display::protocol::app::Item::opacity)>::max()};

/// A grow factor's range for an app, 0 to 1,000. The interface takes the
/// whole of its field, which a slider's own parts use.
inline constexpr display::protocol::app::Bounds kGrowBounds{.min = 0,
                                                            .max = 1000};

/// `value` itself, or `Error::kOutOfRange` when it is outside the `bounds` of
/// the field of the interface it is for, which the caller names, so that each
/// field is kept to its own range.
[[nodiscard]] std::expected<int, Error> Checked(
    display::protocol::app::Bounds bounds, int value);

/// A width, height or maximum as the interface takes it: -1 for `auto` (and,
/// for a maximum, for none), else units from 0 to the `field`'s greatest.
[[nodiscard]] std::expected<std::int32_t, Error> LengthWire(
    const Length &length, display::protocol::app::Bounds field);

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
