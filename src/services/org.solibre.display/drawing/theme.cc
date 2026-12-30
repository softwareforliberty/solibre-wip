#include "theme.h"

#include <kdl.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "colour.h"
#include "glyphs.h"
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
constexpr std::size_t kMaxFallbacks = 7;

// A problem and where it is: a name, or `node <n>`.
struct Problem {
  std::string where;
  std::string what;
};

using Check = std::optional<Problem>;

Problem Malformed(std::size_t index) {
  return {.where = "node " + std::to_string(index), .what = "malformed node"};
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
  return !name.contains('/') && name != "." && name != "..";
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

bool SameFile(const FontRef &a, const FontRef &b) {
  return a.bundle == b.bundle && a.file == b.file;
}

enum class Kind { kColour, kRadius, kSpacing, kFont, kDuration };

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
  if (has(kDurationRoleNames)) {
    return Kind::kDuration;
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
    case Kind::kDuration:
      return theme.durations.contains(token);
  }
  return false;
}

// The node's argument `index` as a string, when it has exactly `count`
// arguments and that one is a string; otherwise null.
const std::string *StringArgument(const Node &node, std::size_t count,
                                  std::size_t index) {
  return node.arguments.size() == count ? AsString(node.arguments[index])
                                        : nullptr;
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
    if (node.name == "fallback") {
      return ReadFallback(node, index);
    }
    return Malformed(index);
  }

  // The name of a well-formed `variant` node: `light` or `dark`, with one
  // argument, no properties and a block.
  static const std::string *VariantName(const Node &node) {
    const std::string *name = StringArgument(node, 1, 0);
    const bool known = name != nullptr && (*name == "light" || *name == "dark");
    return known && node.properties.empty() && node.has_children ? name
                                                                 : nullptr;
  }

  Check ReadVariant(const Node &node, std::size_t index) {
    const std::string *name = VariantName(node);
    if (name == nullptr) {
      return Malformed(index);
    }
    const bool light = *name == "light";
    bool &seen = light ? seen_light_ : seen_dark_;
    if (seen) {
      return Problem{.where = *name, .what = "duplicate"};
    }
    seen = true;
    for (std::size_t i = 0; i < node.children.size(); ++i) {
      if (Check problem = ReadColour(node.children[i], i + 1, light)) {
        return problem;
      }
    }
    return std::nullopt;
  }

  // A `color` node with no type annotation, no properties and no block.
  static bool IsColourNode(const Node &node) {
    return node.name == "color" && !HasTypeAnnotation(node) &&
           node.properties.empty() && !node.has_children;
  }

  Check ReadColour(const Node &node, std::size_t index, bool light) {
    const std::string *token = StringArgument(node, 2, 0);
    const std::string *text = StringArgument(node, 2, 1);
    if (!IsColourNode(node) || token == nullptr || text == nullptr) {
      return Malformed(index);
    }
    if (!IsName(*token)) {
      return Problem{.where = *token, .what = "invalid name"};
    }
    const std::optional<Colour> colour = ParseColour(*text);
    if (!colour) {
      return Problem{.where = *token, .what = "invalid colour"};
    }
    auto &colours = light ? theme_.light : theme_.dark;
    if (!colours.emplace(*token, *colour).second) {
      return Problem{.where = *token, .what = "duplicate"};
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
      return Problem{.where = *token, .what = "invalid name"};
    }
    if (!IsIntegerIn(*number, 0, high)) {
      return Problem{.where = *token, .what = "out of range"};
    }
    if (!tokens.emplace(*token, number->value).second) {
      return Problem{.where = *token, .what = "duplicate"};
    }
    return std::nullopt;
  }

  // What a `font` node says, before any value is checked against its range.
  struct FontShape {
    const std::string *token = nullptr;
    const std::string *bundle = nullptr;
    const std::string *file = nullptr;
    const Number *size = nullptr;
    const Number *weight = nullptr;
  };

  // The shape of a `font` node: a name, and the four properties `bundle`,
  // `file`, `size` and `weight` of the right kinds; nothing when it has any
  // other shape.
  static std::optional<FontShape> ReadFontShape(const Node &node) {
    constexpr std::size_t kProperties = 4;
    if (node.properties.size() != kProperties || node.has_children) {
      return std::nullopt;
    }
    FontShape shape;
    shape.token = StringArgument(node, 1, 0);
    const Value *bundle = FindProperty(node, "bundle");
    const Value *file = FindProperty(node, "file");
    const Value *size = FindProperty(node, "size");
    const Value *weight = FindProperty(node, "weight");
    if (bundle == nullptr || file == nullptr || size == nullptr ||
        weight == nullptr) {
      return std::nullopt;
    }
    shape.bundle = AsString(*bundle);
    shape.file = AsString(*file);
    shape.size = AsNumber(*size);
    shape.weight = AsNumber(*weight);
    return HasValidKinds(shape) ? std::optional(shape) : std::nullopt;
  }

  // Whether every part of the shape is there, with a bundle id and a file name
  // of the right form.
  static bool HasValidKinds(const FontShape &shape) {
    const bool present = shape.token != nullptr && shape.bundle != nullptr &&
                         shape.file != nullptr && shape.size != nullptr &&
                         shape.weight != nullptr;
    return present && IsBundleId(*shape.bundle) && IsFileName(*shape.file);
  }

  Check ReadFont(const Node &node, std::size_t index) {
    const std::optional<FontShape> shape = ReadFontShape(node);
    if (!shape) {
      return Malformed(index);
    }
    const std::string &token = *shape->token;
    if (!IsName(token)) {
      return Problem{.where = token, .what = "invalid name"};
    }
    if (!IsIntegerIn(*shape->size, kMinFontSize, kMaxFontSize) ||
        !IsIntegerIn(*shape->weight, kMinWeight, kMaxWeight)) {
      return Problem{.where = token, .what = "out of range"};
    }
    const FontToken font{
        .name = token,
        .ref = {.bundle = *shape->bundle, .file = *shape->file},
        .size = shape->size->value,
        .weight = shape->weight->value};
    if (theme_.fonts.contains(token)) {
      return Problem{.where = token, .what = "duplicate"};
    }
    if (NamesNewFileBeyondTheLimit(font.ref)) {
      return Problem{.where = token, .what = "too many fonts"};
    }
    theme_.fonts.emplace(token, font);
    theme_.font_order.push_back(token);
    return std::nullopt;
  }

  // The font a `fallback` node names, when it has exactly a well-formed
  // `bundle` and `file`.
  static std::optional<FontRef> FallbackRef(const Node &node) {
    const Value *bundle = FindProperty(node, "bundle");
    const Value *file = FindProperty(node, "file");
    if (node.properties.size() != 2 || !node.arguments.empty() ||
        node.has_children || bundle == nullptr || file == nullptr) {
      return std::nullopt;
    }
    const std::string *bundle_id = AsString(*bundle);
    const std::string *file_name = AsString(*file);
    if (bundle_id == nullptr || file_name == nullptr ||
        !IsBundleId(*bundle_id) || !IsFileName(*file_name)) {
      return std::nullopt;
    }
    return FontRef{.bundle = *bundle_id, .file = *file_name};
  }

  // A `fallback bundle="<id>" file="<name>"` node: at most `kMaxFallbacks`,
  // each a file no earlier fallback named, and within the distinct files'
  // limit. Each fault is a malformed node.
  Check ReadFallback(const Node &node, std::size_t index) {
    const std::optional<FontRef> named = FallbackRef(node);
    if (!named) {
      return Malformed(index);
    }
    const FontRef &ref = *named;
    const bool repeated = std::ranges::any_of(
        theme_.fallbacks,
        [&](const FontRef &known) { return SameFile(known, ref); });
    if (repeated || theme_.fallbacks.size() >= kMaxFallbacks ||
        NamesNewFileBeyondTheLimit(ref)) {
      return Malformed(index);
    }
    theme_.fallbacks.push_back(ref);
    return std::nullopt;
  }

  // Whether `ref` is a file no font token named yet, and the theme already
  // names `kMaxFontFiles` files.
  [[nodiscard]] bool NamesNewFileBeyondTheLimit(const FontRef &ref) const {
    return FontFiles(theme_).size() >= kMaxFontFiles &&
           !std::ranges::any_of(FontFiles(theme_), [&](const FontRef &known) {
             return SameFile(known, ref);
           });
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
      return Problem{.where = *role, .what = "invalid name"};
    }
    if (!theme_.roles.emplace(*role, *token).second) {
      return Problem{.where = *role, .what = "duplicate"};
    }
    role_order_.push_back(*role);
    return std::nullopt;
  }

  // The checks that need every node read, in the spec's order.
  [[nodiscard]] Check CheckWholeFile() const {
    if (!seen_light_) {
      return Problem{.where = "light", .what = "missing variant"};
    }
    if (!seen_dark_) {
      return Problem{.where = "dark", .what = "missing variant"};
    }
    for (const std::string &token : light_order_) {
      if (!theme_.dark.contains(token)) {
        return Problem{.where = token, .what = "missing in dark"};
      }
    }
    for (const std::string &token : dark_order_) {
      if (!theme_.light.contains(token)) {
        return Problem{.where = token, .what = "missing in light"};
      }
    }
    for (const std::string &role : role_order_) {
      const std::optional<Kind> kind = KindOfRole(role);
      const std::string &token = theme_.roles.at(role);
      if (kind && !IsDefined(theme_, *kind, token)) {
        return Problem{.where = role, .what = "unknown token " + token};
      }
    }
    return CheckEveryRoleIsMapped();
  }

  // The scene's roles in the order of its spec, then toolkit-demo's additions
  // in the order of their table: colours, the scroll bar's spacing, durations.
  [[nodiscard]] Check CheckEveryRoleIsMapped() const {
    const auto missing = [this](std::span<const std::string_view> names) {
      for (const std::string_view role : names) {
        if (!theme_.roles.contains(std::string(role))) {
          return Check(
              Problem{.where = std::string(role), .what = "missing role"});
        }
      }
      return Check();
    };
    const std::span<const std::string_view> colours(kColourRoleNames);
    const std::span<const std::string_view> spacings(kSpacingRoleNames);
    for (const auto names :
         {colours.first(kSceneColourRoles),
          std::span<const std::string_view>(kRadiusRoleNames),
          spacings.first(kSceneSpacingRoles),
          std::span<const std::string_view>(kFontRoleNames),
          colours.subspan(kSceneColourRoles),
          spacings.subspan(kSceneSpacingRoles),
          std::span<const std::string_view>(kDurationRoleNames)}) {
      if (Check problem = missing(names)) {
        return problem;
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
  if (text.size() > kMaxThemeBytes) {
    return std::unexpected(ThemeError{"too large"});
  }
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
  for (std::size_t i = 0; i < kDurationRoleNames.size(); ++i) {
    resolved.durations.at(i) =
        Lookup(theme.durations, theme, kDurationRoleNames.at(i));
  }
  for (std::size_t i = 0; i < kFontRoleNames.size(); ++i) {
    resolved.fonts.at(i) = Lookup(theme.fonts, theme, kFontRoleNames.at(i));
    resolved.font_ids.at(i) = static_cast<FontId>(std::distance(
        theme.fonts.begin(), theme.fonts.find(resolved.fonts.at(i).name)));
  }
  return resolved;
}

std::vector<FontRef> FontFiles(const Theme &theme) {
  std::vector<FontRef> files;
  for (const std::string &name : theme.font_order) {
    const FontRef &ref = theme.fonts.at(name).ref;
    if (!std::ranges::any_of(files, [&](const FontRef &known) {
          return SameFile(known, ref);
        })) {
      files.push_back(ref);
    }
  }
  for (const FontRef &ref : theme.fallbacks) {
    if (!std::ranges::any_of(files, [&](const FontRef &known) {
          return SameFile(known, ref);
        })) {
      files.push_back(ref);
    }
  }
  return files;
}

}  // namespace solibre::display
