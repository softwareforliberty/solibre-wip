#include "fixup.h"

#include <kdl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"

namespace solibre::config {

namespace {

// The longest shortest form of a double is 24 characters.
constexpr std::size_t kDoubleBufferBytes = 32;
constexpr int kDecimal = 10;
constexpr int kHex = 16;
constexpr int kOctal = 8;
constexpr int kBinary = 2;

/// A KDL integer's base from its prefix, which it drops from `digits`.
int TakeBase(std::string_view &digits) {
  if (digits.size() > 2 && digits.front() == '0') {
    int base = kDecimal;
    switch (digits[1]) {
      case 'x':
        base = kHex;
        break;
      case 'o':
        base = kOctal;
        break;
      case 'b':
        base = kBinary;
        break;
      default:
        break;
    }
    if (base != kDecimal) {
      digits.remove_prefix(2);
      return base;
    }
  }
  return kDecimal;
}

// `0x` and nothing after it has a prefix and no digits; TakeBase keeps it as
// text from_chars then refuses.
constexpr std::uint64_t kInt64Limit = std::uint64_t{1} << 63;

std::optional<std::int64_t> WithSign(std::uint64_t magnitude, bool negative) {
  if (negative) {
    if (magnitude > kInt64Limit) {
      return std::nullopt;
    }
    return static_cast<std::int64_t>(0 - magnitude);
  }
  if (magnitude >= kInt64Limit) {
    return std::nullopt;
  }
  return static_cast<std::int64_t>(magnitude);
}

constexpr std::size_t kRgbDigits = 6;
constexpr std::size_t kRgbaDigits = 8;
constexpr unsigned kNibbleBits = 4;
constexpr unsigned kNibbleMask = 0xFU;
constexpr std::size_t kOpaqueChannels = 3;
constexpr std::size_t kAllChannels = 4;
constexpr std::string_view kLowerDigits = "0123456789abcdef";

// The value of one hex digit, either case, or nothing.
std::optional<unsigned> HexValue(char digit) {
  const std::size_t at = kLowerDigits.find(
      static_cast<char>(std::tolower(static_cast<unsigned char>(digit))));
  if (at == std::string_view::npos) {
    return std::nullopt;
  }
  return static_cast<unsigned>(at);
}

// `#rrggbb` or `#rrggbbaa`, either case.
std::optional<Colour> ParseColour(std::string_view text) {
  if (!text.starts_with('#')) {
    return std::nullopt;
  }
  text.remove_prefix(1);
  if (text.size() != kRgbDigits && text.size() != kRgbaDigits) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> channels;
  for (std::size_t i = 0; i < text.size(); i += 2) {
    const std::optional<unsigned> high = HexValue(text.at(i));
    const std::optional<unsigned> low = HexValue(text.at(i + 1));
    if (!high || !low) {
      return std::nullopt;
    }
    channels.push_back(
        static_cast<std::uint8_t>((*high << kNibbleBits) | *low));
  }
  channels.resize(kAllChannels, kOpaque);
  return Colour::Rgba(channels.at(0), channels.at(1), channels.at(2),
                      channels.at(3));
}

// `#rrggbb` when opaque, else `#rrggbbaa`, in lower case.
std::string ColourText(const Colour &colour) {
  const std::array<std::uint8_t, kAllChannels> channels = {
      colour.red, colour.green, colour.blue, colour.alpha};
  const std::size_t count =
      colour.alpha == kOpaque ? kOpaqueChannels : kAllChannels;
  std::string text = "#";
  for (const std::uint8_t channel : std::span(channels).first(count)) {
    text += kLowerDigits.at(channel >> kNibbleBits);
    text += kLowerDigits.at(channel & kNibbleMask);
  }
  return text;
}

std::optional<Scalar> IntegerOf(const kdl::Value &argument) {
  if (const auto parsed = IntegerArgument(argument)) {
    return Scalar(*parsed);
  }
  return std::nullopt;
}

std::optional<Scalar> ColourOf(const kdl::Value &argument) {
  const auto *text = std::get_if<std::string>(&argument.data);
  if (text == nullptr) {
    return std::nullopt;
  }
  if (const auto colour = ParseColour(*text)) {
    return Scalar(*colour);
  }
  return std::nullopt;
}

// One argument as a scalar of the key's base, or nothing when it is another
// type. The argument's annotation is ignored.
std::optional<Scalar> ScalarOf(Base base, const kdl::Value &argument) {
  switch (base) {
    case Base::kBool:
      if (const auto *flag = std::get_if<bool>(&argument.data)) {
        return Scalar(*flag);
      }
      break;
    case Base::kInt:
      return IntegerOf(argument);
    case Base::kDouble:
      if (const auto *number = std::get_if<kdl::Number>(&argument.data)) {
        return Scalar(number->value);
      }
      break;
    case Base::kString:
    case Base::kEnum:
      if (const auto *text = std::get_if<std::string>(&argument.data)) {
        return Scalar(*text);
      }
      break;
    case Base::kColour:
      return ColourOf(argument);
  }
  return std::nullopt;
}

kdl::Value ArgumentOf(const Scalar &scalar) {
  kdl::Value argument;
  std::visit(
      [&argument](const auto &held) {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (std::is_same_v<Held, std::int64_t>) {
          argument.data = kdl::Number{.text = std::to_string(held),
                                      .value = static_cast<double>(held),
                                      .is_integer = true};
        } else if constexpr (std::is_same_v<Held, double>) {
          argument.data = kdl::Number{
              .text = DoubleText(held), .value = held, .is_integer = false};
        } else if constexpr (std::is_same_v<Held, Colour>) {
          argument.data = ColourText(held);
        } else {
          argument.data = held;
        }
      },
      scalar);
  return argument;
}

// A key's value from its node's arguments, or nothing when one has the wrong
// type or the value breaks the key's constraints.
std::optional<Value> ValueOf(const KeySpec &spec, const kdl::Node &node) {
  std::vector<Scalar> scalars;
  for (const kdl::Value &argument : node.arguments) {
    std::optional<Scalar> scalar = ScalarOf(spec.kind.base, argument);
    if (!scalar) {
      return std::nullopt;
    }
    scalars.push_back(std::move(*scalar));
  }
  Value value;
  if (spec.kind.list) {
    value = Value::List(std::move(scalars));
  } else if (scalars.size() == 1) {
    value = std::visit([](const auto &held) { return Value{held}; },
                       scalars.front());
  } else {
    return std::nullopt;
  }
  if (!IsValid(spec, value)) {
    return std::nullopt;
  }
  return value;
}

// What a walk of the schema knows of the node it is under: the node itself,
// or only that it is missing or invalid.
struct Parent {
  const kdl::Node *node = nullptr;
  ReadState state = ReadState::kValid;
};

Parent Child(const Parent &parent, const KeySpec &spec) {
  if (parent.state != ReadState::kValid) {
    return Parent{.node = nullptr, .state = parent.state};
  }
  const kdl::Node *node = LastChild(*parent.node, spec.name);
  if (node == nullptr) {
    return Parent{.node = nullptr, .state = ReadState::kMissing};
  }
  const bool fits = !spec.is_group || IsGroupNode(*node);
  return Parent{.node = node,
                .state = fits ? ReadState::kValid : ReadState::kInvalid};
}

}  // namespace

std::optional<std::int64_t> IntegerArgument(const kdl::Value &argument) {
  const auto *number = std::get_if<kdl::Number>(&argument.data);
  if (number == nullptr || !number->is_integer) {
    return std::nullopt;
  }
  return ParseInteger(number->text);
}

std::optional<std::int64_t> ParseInteger(std::string_view text) {
  std::string digits;
  std::ranges::copy_if(text, std::back_inserter(digits),
                       [](char c) { return c != '_'; });
  std::string_view view = digits;
  const bool negative = !view.empty() && view.front() == '-';
  if (!view.empty() && (view.front() == '-' || view.front() == '+')) {
    view.remove_prefix(1);
  }
  const int base = TakeBase(view);
  std::uint64_t magnitude = 0;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const char *const end = view.data() + view.size();
  const auto parsed = std::from_chars(view.data(), end, magnitude, base);
  if (view.empty() || parsed.ec != std::errc() || parsed.ptr != end) {
    return std::nullopt;
  }
  return WithSign(magnitude, negative);
}

std::string DoubleText(double value) {
  std::array<char, kDoubleBufferBytes> buffer{};
  // The end of the buffer to_chars writes into.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  char *const end = buffer.data() + buffer.size();
  const auto written = std::to_chars(buffer.data(), end, value);
  std::string text(buffer.data(), written.ptr);
  if (text.find_first_of(".e") == std::string::npos) {
    text += ".0";
  }
  return text;
}

const kdl::Node *LastChild(const kdl::Node &parent, std::string_view name) {
  const auto found = std::ranges::find(
      parent.children.rbegin(), parent.children.rend(), name, &kdl::Node::name);
  return found == parent.children.rend() ? nullptr : &*found;
}

bool IsGroupNode(const kdl::Node &node) {
  return node.has_children && node.arguments.empty() && node.properties.empty();
}

ReadResult ReadKey(const KeySpec &spec, const kdl::Node *node) {
  if (node == nullptr) {
    return ReadResult{};
  }
  const bool shaped = node->properties.empty() && !node->has_children;
  std::optional<Value> value;
  if (shaped) {
    value = ValueOf(spec, *node);
  }
  if (!value) {
    return ReadResult{.state = ReadState::kInvalid, .value = {}};
  }
  return ReadResult{.state = ReadState::kValid, .value = std::move(*value)};
}

EffectiveResult Effective(const kdl::Node &config, const SchemaTree &tree) {
  EffectiveResult result;
  result.values = Defaults(tree);
  // The walk's parents by depth: entries come in preorder.
  std::vector<Parent> parents;
  KeyId key = 0;
  for (const KeySpec &spec : tree.entries) {
    parents.resize(spec.depth);
    const Parent parent =
        spec.depth == 0 ? Parent{.node = &config, .state = ReadState::kValid}
                        : parents.back();
    Parent here = Child(parent, spec);
    if (!spec.is_group && here.state == ReadState::kValid) {
      ReadResult read = ReadKey(spec, here.node);
      here.state = read.state;
      if (read.state == ReadState::kValid) {
        result.values[key] = std::move(read.value);
      }
    }
    if (!spec.is_group) {
      ++key;
      if (here.state == ReadState::kInvalid) {
        result.invalid.push_back(spec.path);
      } else if (here.state == ReadState::kMissing) {
        result.missing.push_back(spec.path);
      }
    }
    parents.push_back(here);
  }
  return result;
}

kdl::Node KeyNode(const std::string &name, const Value &value) {
  kdl::Node node;
  node.name = name;
  if (const auto *list = std::get_if<std::vector<Scalar>>(&value.data)) {
    std::ranges::transform(*list, std::back_inserter(node.arguments),
                           ArgumentOf);
    return node;
  }
  std::visit(
      [&node](const auto &held) {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (!std::is_same_v<Held, std::vector<Scalar>>) {
          node.arguments.push_back(ArgumentOf(Scalar(held)));
        }
      },
      value.data);
  return node;
}

kdl::Node GroupNode(const std::string &name) {
  kdl::Node node;
  node.name = name;
  node.has_children = true;
  return node;
}

std::string ValueText(const Value &value) {
  kdl::Document document;
  document.nodes.push_back(KeyNode("k", value));
  const auto written = kdl::Write(document);
  if (!written) {
    return {};
  }
  // The text is `k`, a space and the arguments, or `k` alone, then a line
  // end.
  std::string_view text = *written;
  text.remove_prefix(std::min<std::size_t>(2, text.size()));
  while (text.ends_with('\n')) {
    text.remove_suffix(1);
  }
  return std::string(text);
}

}  // namespace solibre::config
