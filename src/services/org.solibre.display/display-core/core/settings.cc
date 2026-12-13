#include "settings.h"

#include <kdl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace solibre::display {
namespace {

constexpr std::string_view kInvalid = "invalid settings";
constexpr double kMinScale = 1;
constexpr double kMaxScale = 4;
constexpr double kScaleUnits = 256;

using StringMember = std::string KeyboardSettings::*;

// The keyboard node's properties, and the setting each one gives.
constexpr std::array<std::pair<std::string_view, StringMember>, 5>
    kKeyboardProperties = {{{"rules", &KeyboardSettings::rules},
                            {"model", &KeyboardSettings::model},
                            {"layout", &KeyboardSettings::layout},
                            {"variant", &KeyboardSettings::variant},
                            {"options", &KeyboardSettings::options}}};

// Parses the text, and gives its one node, which has the given name and no
// arguments, children or type annotations. The problem is the parser's
// message or `invalid settings`.
std::expected<kdl::Document, std::string> ReadFile(std::string_view text,
                                                   std::string_view name) {
  auto document = kdl::Parse(text);
  if (!document) {
    return std::unexpected(document.error().Message());
  }
  if (document->nodes.size() != 1) {
    return std::unexpected(std::string(kInvalid));
  }
  const kdl::Node &node = document->nodes.front();
  const bool typed = std::ranges::any_of(
      node.properties, [](const auto &p) { return p.second.type.has_value(); });
  if (node.name != name || node.type || typed || !node.arguments.empty() ||
      node.has_children) {
    return std::unexpected(std::string(kInvalid));
  }
  return std::move(*document);
}

// The setting that a property names, or null for one that is not a keyboard
// setting.
StringMember KeyboardMember(std::string_view name) {
  for (const auto &[property, member] : kKeyboardProperties) {
    if (property == name) {
      return member;
    }
  }
  return nullptr;
}

// The settings in the keyboard node's properties, or nothing when one is not
// a string or not a keyboard setting.
std::optional<KeyboardSettings> ReadKeyboardNode(const kdl::Node &node) {
  KeyboardSettings settings;
  for (const auto &[name, value] : node.properties) {
    const std::string *string = std::get_if<std::string>(&value.data);
    const StringMember member = KeyboardMember(name);
    if (string == nullptr || member == nullptr) {
      return std::nullopt;
    }
    settings.*member = *string;
  }
  return settings;
}

bool IsValidScale(double scale) {
  return scale >= kMinScale && scale <= kMaxScale;
}

// The scale in the display node's properties, or nothing when the node has a
// property that is not a scale from 1 to 4.
std::optional<double> ReadDisplayNode(const kdl::Node &node) {
  double scale = DisplayRead().scale;
  for (const auto &[name, value] : node.properties) {
    const auto *number = std::get_if<kdl::Number>(&value.data);
    if (name != "scale" || number == nullptr || !IsValidScale(number->value)) {
      return std::nullopt;
    }
    scale = number->value;
  }
  return scale;
}

}  // namespace

KeyboardRead ReadKeyboardSettings(std::optional<std::string_view> text) {
  KeyboardRead read;
  if (!text) {
    return read;
  }
  const auto document = ReadFile(*text, "keyboard");
  if (!document) {
    read.problem = document.error();
    return read;
  }
  if (const auto settings = ReadKeyboardNode(document->nodes.front())) {
    read.settings = *settings;
  } else {
    read.problem = std::string(kInvalid);
  }
  return read;
}

DisplayRead ReadDisplaySettings(std::optional<std::string_view> text) {
  DisplayRead read;
  if (!text) {
    return read;
  }
  const auto document = ReadFile(*text, "display");
  if (!document) {
    read.problem = document.error();
    return read;
  }
  if (const auto scale = ReadDisplayNode(document->nodes.front())) {
    read.scale = *scale;
  } else {
    read.problem = std::string(kInvalid);
  }
  return read;
}

double RoundedScale(double scale) {
  return std::round(scale * kScaleUnits) / kScaleUnits;
}

std::uint32_t ScaleUnits(double rounded_scale) {
  return static_cast<std::uint32_t>(std::lround(rounded_scale * kScaleUnits));
}

}  // namespace solibre::display
