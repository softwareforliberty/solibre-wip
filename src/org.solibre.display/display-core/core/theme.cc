#include "theme.h"

#include <kdl.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "colour.h"
#include "roles.h"

namespace solibre::display {
namespace {

using solibre::kdl::Node;
using solibre::kdl::Number;
using solibre::kdl::Value;

constexpr double kMaxLength = 1000;
constexpr double kMaxDuration = 10000;
constexpr double kMinFontSize = 1;
constexpr double kMaxFontSize = 512;
constexpr double kMinWeight = 1;
constexpr double kMaxWeight = 1000;

// A problem and where it is: a name, or `node <n>`.
struct Problem {
  std::string where;
  std::string what;
};

using Check = std::optional<Problem>;

Problem Malformed(std::size_t index) {
  return {"node " + std::to_string(index), "malformed node"};
}

bool IsLower(char c) { return c >= 'a' && c <= 'z'; }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

bool IsAlphanumeric(char c) { return IsLower(c) || IsDigit(c); }

// `[a-z][a-z0-9]*([.-][a-z0-9]+)*`.
bool IsName(std::string_view name) {
  if (name.empty() || !IsLower(name.front())) {
    return false;
  }
  for (std::size_t i = 1; i < name.size(); ++i) {
    const bool separator = name[i] == '.' || name[i] == '-';
    // A separator needs an alphanumeric after it, and anything else must be
    // one itself.
    const std::size_t at = separator ? i + 1 : i;
    if (at >= name.size() || !IsAlphanumeric(name[at])) {
      return false;
    }
  }
  return true;
}

// One label of a bundle id: `[a-z0-9]+(-[a-z0-9]+)*`.
bool IsBundleLabel(std::string_view label) {
  if (label.empty() || label.front() == '-' || label.back() == '-') {
    return false;
  }
  for (std::size_t i = 0; i < label.size(); ++i) {
    const char c = label[i];
    const bool dash_after_dash = c == '-' && i > 0 && label[i - 1] == '-';
    if (dash_after_dash || (c != '-' && !IsAlphanumeric(c))) {
      return false;
    }
  }
  return true;
}

// Two or more such labels joined by `.`.
bool IsBundleId(std::string_view id) {
  std::size_t labels = 0;
  while (true) {
    const std::size_t dot = id.find('.');
    if (!IsBundleLabel(id.substr(0, dot))) {
      return false;
    }
    ++labels;
    if (dot == std::string_view::npos) {
      return labels >= 2;
    }
    id.remove_prefix(dot + 1);
  }
}

bool IsFileName(std::string_view name) {
  return name.find('/') == std::string_view::npos && name != "." &&
         name != "..";
}

const std::string *AsString(const Value &value) {
  return std::get_if<std::string>(&value.data);
}

const Number *AsNumber(const Value &value) {
  return std::get_if<Number>(&value.data);
}

bool HasTypeAnnotation(const Node &node) {
  return node.type.has_value() ||
         std::ranges::any_of(
             node.arguments,
             [](const Value &value) { return value.type.has_value(); }) ||
         std::ranges::any_of(node.properties, [](const auto &property) {
           return property.second.type.has_value();
         });
}

// An integer in [low, high].
bool IsIntegerIn(const Number &number, double low, double high) {
  return number.is_integer && number.value >= low && number.value <= high;
}

// The property of that name, or null.
const Value *FindProperty(const Node &node, std::string_view name) {
  for (const auto &[key, value] : node.properties) {
    if (key == name) {
      return &value;
    }
  }
  return nullptr;
}

enum class Kind { kColour, kRadius, kSpacing, kFont };

// What kind of token a role of the scene names, if it is one.
std::optional<Kind> KindOfRole(std::string_view role) {
  const auto has = [&](const auto &names) {
    return std::ranges::find(names, role) != names.end();
  };
  if (has(kColourRoleNames)) {
    return Kind::kColour;
  }
  if (has(kRadiusRoleNames)) {
    return Kind::kRadius;
  }
  if (has(kSpacingRoleNames)) {
    return Kind::kSpacing;
  }
  if (has(kFontRoleNames)) {
    return Kind::kFont;
  }
  return std::nullopt;
}

bool IsDefined(const Theme &theme, Kind kind, const std::string &token) {
  switch (kind) {
    case Kind::kColour:
      return theme.light.contains(token);
    case Kind::kRadius:
      return theme.radii.contains(token);
    case Kind::kSpacing:
      return theme.spacings.contains(token);
    case Kind::kFont:
      return theme.fonts.contains(token);
  }
  return false;
}

// Reads the nodes of the document one at a time, as the spec's table has
// them, then makes the checks that need the whole file.
class Loader {
 public:
  /// Reads the nodes, giving the first problem.
  Check Run(const kdl::Document &document) {
    for (std::size_t i = 0; i < document.nodes.size(); ++i) {
      if (Check problem = ReadNode(document.nodes[i], i + 1)) {
        return problem;
      }
    }
    return CheckWholeFile();
  }

  /// The theme read so far.
  [[nodiscard]] Theme Take() { return std::move(theme_); }

 private:
  Check ReadNode(const Node &node, std::size_t index) {
    if (HasTypeAnnotation(node)) {
      return Malformed(index);
    }
    if (node.name == "variant") {
      return ReadVariant(node, index);
    }
    if (node.name == "radius") {
      return ReadNumber(node, index, theme_.radii, kMaxLength);
    }
    if (node.name == "spacing") {
      return ReadNumber(node, index, theme_.spacings, kMaxLength);
    }
    if (node.name == "duration") {
      return ReadNumber(node, index, theme_.durations, kMaxDuration);
    }
    if (node.name == "font") {
      return ReadFont(node, index);
    }
    if (node.name == "role") {
      return ReadRole(node, index);
    }
    return Malformed(index);
  }

  Check ReadVariant(const Node &node, std::size_t index) {
    const std::string *name =
        node.arguments.size() == 1 ? AsString(node.arguments[0]) : nullptr;
    if (name == nullptr || (*name != "light" && *name != "dark") ||
        !node.properties.empty() || !node.has_children) {
      return Malformed(index);
    }
    const bool light = *name == "light";
    bool &seen = light ? seen_light_ : seen_dark_;
    if (seen) {
      return Problem{*name, "duplicate"};
    }
    seen = true;
    for (std::size_t i = 0; i < node.children.size(); ++i) {
      if (Check problem = ReadColour(node.children[i], i + 1, light)) {
        return problem;
      }
    }
    return std::nullopt;
  }

  Check ReadColour(const Node &node, std::size_t index, bool light) {
    const std::string *token =
        node.arguments.size() == 2 ? AsString(node.arguments[0]) : nullptr;
    const std::string *text =
        node.arguments.size() == 2 ? AsString(node.arguments[1]) : nullptr;
    if (node.name != "color" || HasTypeAnnotation(node) || token == nullptr ||
        text == nullptr || !node.properties.empty() || node.has_children) {
      return Malformed(index);
    }
    if (!IsName(*token)) {
      return Problem{*token, "invalid name"};
    }
    const std::optional<Colour> colour = ParseColour(*text);
    if (!colour) {
      return Problem{*token, "invalid colour"};
    }
    auto &colours = light ? theme_.light : theme_.dark;
    if (!colours.emplace(*token, *colour).second) {
      return Problem{*token, "duplicate"};
    }
    (light ? light_order_ : dark_order_).push_back(*token);
    return std::nullopt;
  }

  // `radius`, `spacing` and `duration`: a name and an integer from 0 to `high`.
  static Check ReadNumber(const Node &node, std::size_t index,
                          std::map<std::string, double> &tokens, double high) {
    const std::string *token =
        node.arguments.size() == 2 ? AsString(node.arguments[0]) : nullptr;
    const Number *number =
        node.arguments.size() == 2 ? AsNumber(node.arguments[1]) : nullptr;
    if (token == nullptr || number == nullptr || !node.properties.empty() ||
        node.has_children) {
      return Malformed(index);
    }
    if (!IsName(*token)) {
      return Problem{*token, "invalid name"};
    }
    if (!IsIntegerIn(*number, 0, high)) {
      return Problem{*token, "out of range"};
    }
    if (!tokens.emplace(*token, number->value).second) {
      return Problem{*token, "duplicate"};
    }
    return std::nullopt;
  }

  Check ReadFont(const Node &node, std::size_t index) {
    constexpr std::size_t kProperties = 4;
    const std::string *token =
        node.arguments.size() == 1 ? AsString(node.arguments[0]) : nullptr;
    const Value *bundle = FindProperty(node, "bundle");
    const Value *file = FindProperty(node, "file");
    const Value *size = FindProperty(node, "size");
    const Value *weight = FindProperty(node, "weight");
    if (token == nullptr || node.properties.size() != kProperties ||
        node.has_children || bundle == nullptr || file == nullptr ||
        size == nullptr || weight == nullptr) {
      return Malformed(index);
    }
    const std::string *bundle_id = AsString(*bundle);
    const std::string *file_name = AsString(*file);
    const Number *size_number = AsNumber(*size);
    const Number *weight_number = AsNumber(*weight);
    if (bundle_id == nullptr || file_name == nullptr ||
        size_number == nullptr || weight_number == nullptr ||
        !IsBundleId(*bundle_id) || !IsFileName(*file_name)) {
      return Malformed(index);
    }
    if (!IsName(*token)) {
      return Problem{*token, "invalid name"};
    }
    if (!IsIntegerIn(*size_number, kMinFontSize, kMaxFontSize) ||
        !IsIntegerIn(*weight_number, kMinWeight, kMaxWeight)) {
      return Problem{*token, "out of range"};
    }
    const FontToken font{*token,
                         {*bundle_id, *file_name},
                         size_number->value,
                         weight_number->value};
    if (!theme_.fonts.emplace(*token, font).second) {
      return Problem{*token, "duplicate"};
    }
    return std::nullopt;
  }

  Check ReadRole(const Node &node, std::size_t index) {
    const std::string *role =
        node.arguments.size() == 2 ? AsString(node.arguments[0]) : nullptr;
    const std::string *token =
        node.arguments.size() == 2 ? AsString(node.arguments[1]) : nullptr;
    if (role == nullptr || token == nullptr || !node.properties.empty() ||
        node.has_children) {
      return Malformed(index);
    }
    if (!IsName(*role)) {
      return Problem{*role, "invalid name"};
    }
    if (!theme_.roles.emplace(*role, *token).second) {
      return Problem{*role, "duplicate"};
    }
    role_order_.push_back(*role);
    return std::nullopt;
  }

  // The checks that need every node read, in the spec's order.
  [[nodiscard]] Check CheckWholeFile() const {
    if (!seen_light_) {
      return Problem{"light", "missing variant"};
    }
    if (!seen_dark_) {
      return Problem{"dark", "missing variant"};
    }
    for (const std::string &token : light_order_) {
      if (!theme_.dark.contains(token)) {
        return Problem{token, "missing in dark"};
      }
    }
    for (const std::string &token : dark_order_) {
      if (!theme_.light.contains(token)) {
        return Problem{token, "missing in light"};
      }
    }
    for (const std::string &role : role_order_) {
      const std::optional<Kind> kind = KindOfRole(role);
      const std::string &token = theme_.roles.at(role);
      if (kind && !IsDefined(theme_, *kind, token)) {
        return Problem{role, "unknown token " + token};
      }
    }
    return CheckEveryRoleIsMapped();
  }

  [[nodiscard]] Check CheckEveryRoleIsMapped() const {
    for (const auto names :
         {std::span<const std::string_view>(kColourRoleNames),
          std::span<const std::string_view>(kRadiusRoleNames),
          std::span<const std::string_view>(kSpacingRoleNames),
          std::span<const std::string_view>(kFontRoleNames)}) {
      for (const std::string_view role : names) {
        if (!theme_.roles.contains(std::string(role))) {
          return Problem{std::string(role), "missing role"};
        }
      }
    }
    return std::nullopt;
  }

  Theme theme_;
  bool seen_light_ = false;
  bool seen_dark_ = false;
  // Names in file order, which the map keeps sorted instead.
  std::vector<std::string> light_order_;
  std::vector<std::string> dark_order_;
  std::vector<std::string> role_order_;
};

// The token a role names, in the map of its kind.
template <typename Value>
const Value &Lookup(const std::map<std::string, Value> &tokens,
                    const Theme &theme, std::string_view role) {
  return tokens.at(theme.roles.at(std::string(role)));
}

}  // namespace

std::expected<Theme, ThemeError> LoadTheme(std::string_view text) {
  const auto document = kdl::Parse(text);
  if (!document) {
    return std::unexpected(ThemeError{document.error().Message()});
  }
  Loader loader;
  if (const Check problem = loader.Run(*document)) {
    return std::unexpected(ThemeError{problem->where + ": " + problem->what});
  }
  return loader.Take();
}

ResolvedTheme Resolve(const Theme &theme, Variant variant) {
  const auto &colours = variant == Variant::kLight ? theme.light : theme.dark;
  ResolvedTheme resolved;
  for (std::size_t i = 0; i < kColourRoleNames.size(); ++i) {
    resolved.colours.at(i) = Lookup(colours, theme, kColourRoleNames.at(i));
  }
  for (std::size_t i = 0; i < kRadiusRoleNames.size(); ++i) {
    resolved.radii.at(i) = Lookup(theme.radii, theme, kRadiusRoleNames.at(i));
  }
  for (std::size_t i = 0; i < kSpacingRoleNames.size(); ++i) {
    resolved.spacings.at(i) =
        Lookup(theme.spacings, theme, kSpacingRoleNames.at(i));
  }
  for (std::size_t i = 0; i < kFontRoleNames.size(); ++i) {
    resolved.fonts.at(i) = Lookup(theme.fonts, theme, kFontRoleNames.at(i));
  }
  return resolved;
}

}  // namespace solibre::display
