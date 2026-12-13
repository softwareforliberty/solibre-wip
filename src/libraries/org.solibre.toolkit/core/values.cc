#include "values.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "protocol/app.h"
#include "scene/limits.h"
#include "scene/values.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;
namespace scene = display::scene;
template <typename T>
using Result = std::expected<T, Error>;

// The byte that begins a UTF-8 continuation: 10xxxxxx.
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;

// A number as the shortest text that reads back as it.
std::string Written(double value) { return std::format("{}", value); }

std::string Written(int value) { return std::to_string(value); }

}  // namespace

Result<int> Checked(app::Bounds bounds, int value) {
  if (value < bounds.min || value > bounds.max) {
    return std::unexpected(Error::kOutOfRange);
  }
  return value;
}

Result<std::int32_t> LengthWire(const Length &length, app::Bounds field) {
  if (length.is_auto) {
    return -1;
  }
  if (length.units < 0) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Checked(field, length.units);
}

Result<std::string> OffsetWire(Offset offset) {
  std::string text = Written(offset.amount) + (offset.percent ? "%" : "");
  if (!scene::ParseOffset(text)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return text;
}

Result<std::string> NameWire(std::string_view name) {
  if (name.size() > scene::kMaxValueBytes) {
    return std::unexpected(Error::kOutOfRange);
  }
  return std::string(name);
}

Result<std::string> MetricWire(const Metric &metric) {
  if (!metric.role.empty()) {
    return NameWire(metric.role);
  }
  if (metric.units < 0 || metric.units > scene::kMaxSpacing) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Written(metric.units);
}

Result<std::string> DurationWire(const Duration &duration) {
  if (!duration.role.empty()) {
    return NameWire(duration.role);
  }
  const auto time = duration.time.count();
  if (time < 0 || static_cast<double>(time) > scene::kMaxDurationMs) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Written(static_cast<int>(time));
}

namespace {

Result<std::string> OpacityKeyframeWire(const Keyframe &keyframe) {
  if (keyframe.kind != Keyframe::Kind::kOpacity) {
    return std::unexpected(Error::kOutOfRange);
  }
  const auto opacity = Checked(kOpacityBounds, keyframe.opacity);
  return opacity ? Result<std::string>(Written(*opacity))
                 : std::unexpected(opacity.error());
}

Result<std::string> OffsetKeyframeWire(const Keyframe &keyframe) {
  if (keyframe.kind != Keyframe::Kind::kPosition) {
    return std::unexpected(Error::kOutOfRange);
  }
  const auto x = OffsetWire(keyframe.x);
  const auto y = OffsetWire(keyframe.y);
  if (!x || !y) {
    return std::unexpected(Error::kOutOfRange);
  }
  return *x + " " + *y;
}

}  // namespace

Result<std::string> KeyframeWire(Property property, const Keyframe &keyframe) {
  switch (property) {
    case Property::kOpacity:
      return OpacityKeyframeWire(keyframe);
    case Property::kOffset:
      return OffsetKeyframeWire(keyframe);
    case Property::kFill:
    case Property::kBorder:
    case Property::kColour:
      if (keyframe.kind == Keyframe::Kind::kColour) {
        return NameWire(keyframe.colour);
      }
      break;
  }
  return std::unexpected(Error::kOutOfRange);
}

std::string LabelFor(std::string_view text) {
  std::size_t end = std::min<std::size_t>(text.size(), app::kItemLabel.max);
  // A cut that lands inside a code point backs up to the code point's start.
  while (end > 0 && end < text.size() &&
         (static_cast<unsigned char>(text[end]) & kContinuationMask) ==
             kContinuation) {
    --end;
  }
  return std::string(text.substr(0, end));
}

app::Justify ToWire(Justify justify) {
  switch (justify) {
    case Justify::kStart:
      return app::Justify::kStart;
    case Justify::kCentre:
      return app::Justify::kCentre;
    case Justify::kEnd:
      return app::Justify::kEnd;
    case Justify::kSpaceBetween:
      return app::Justify::kSpaceBetween;
  }
  return app::Justify::kStart;
}

app::Align ToWire(Align align) {
  switch (align) {
    case Align::kStart:
      return app::Align::kStart;
    case Align::kCentre:
      return app::Align::kCentre;
    case Align::kEnd:
      return app::Align::kEnd;
    case Align::kStretch:
      return app::Align::kStretch;
  }
  return app::Align::kStart;
}

app::AlignSelf ToWire(AlignSelf align) {
  switch (align) {
    case AlignSelf::kAuto:
      return app::AlignSelf::kAuto;
    case AlignSelf::kStart:
      return app::AlignSelf::kStart;
    case AlignSelf::kCentre:
      return app::AlignSelf::kCentre;
    case AlignSelf::kEnd:
      return app::AlignSelf::kEnd;
    case AlignSelf::kStretch:
      return app::AlignSelf::kStretch;
  }
  return app::AlignSelf::kAuto;
}

app::TextAlign ToWire(TextAlign align) {
  switch (align) {
    case TextAlign::kStart:
      return app::TextAlign::kStart;
    case TextAlign::kCentre:
      return app::TextAlign::kCentre;
    case TextAlign::kEnd:
      return app::TextAlign::kEnd;
  }
  return app::TextAlign::kStart;
}

app::TextWrap ToWire(Wrap wrap) {
  switch (wrap) {
    case Wrap::kNone:
      return app::TextWrap::kNone;
    case Wrap::kWords:
      return app::TextWrap::kWords;
  }
  return app::TextWrap::kNone;
}

app::Overflow ToWire(Overflow overflow) {
  switch (overflow) {
    case Overflow::kClip:
      return app::Overflow::kClip;
    case Overflow::kEllipsis:
      return app::Overflow::kEllipsis;
  }
  return app::Overflow::kClip;
}

app::Easing ToWire(Easing easing) {
  switch (easing) {
    case Easing::kLinear:
      return app::Easing::kLinear;
    case Easing::kEaseIn:
      return app::Easing::kEaseIn;
    case Easing::kEaseOut:
      return app::Easing::kEaseOut;
    case Easing::kEaseInOut:
      return app::Easing::kEaseInOut;
  }
  return app::Easing::kLinear;
}

app::Property ToWire(Property property) {
  switch (property) {
    case Property::kFill:
      return app::Property::kFill;
    case Property::kBorder:
      return app::Property::kBorder;
    case Property::kColour:
      return app::Property::kColour;
    case Property::kOpacity:
      return app::Property::kOpacity;
    case Property::kOffset:
      return app::Property::kOffset;
  }
  return app::Property::kFill;
}

}  // namespace solibre::toolkit::detail
