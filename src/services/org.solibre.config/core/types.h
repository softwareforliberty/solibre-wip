// The config library's vocabulary: what the public header re-exports and the
// untyped engine, the protocol and the service share. Pure; no system call.
#ifndef SOLIBRE_CONFIG_CORE_TYPES_H_
#define SOLIBRE_CONFIG_CORE_TYPES_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace solibre::config {

/// The most a config's values take, encoded (R8, the spec's Limits).
inline constexpr std::size_t kValuesLimit = std::size_t{32} * 1024;

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// Where a config lives.
enum class Scope { kEdition, kMachine };

/// Why the service, or the library, refused.
enum class Refusal { kInvalidName, kInvalidSchema, kNotPermitted, kLimit };

/// A refusal of the service, or of the schema or name the app gave.
struct Error {
  /// Which rule or limit refused.
  Refusal refusal = Refusal::kInvalidName;
  /// What the refusal names, for the app's log.
  std::string message;
};

/// Where the red channel sits in a `0xRRGGBB`.
inline constexpr unsigned kRedShift = 16;
/// Where the green channel sits in a `0xRRGGBB`.
inline constexpr unsigned kGreenShift = 8;

/// The alpha of a colour with none given.
inline constexpr std::uint8_t kOpaque = 255;

/// An 8-bit red, green, blue and alpha colour. `Colour{0xRRGGBB}` is opaque.
struct Colour {
  /// The red channel.
  std::uint8_t red = 0;
  /// The green channel.
  std::uint8_t green = 0;
  /// The blue channel.
  std::uint8_t blue = 0;
  /// The alpha channel; 255 is opaque.
  std::uint8_t alpha = kOpaque;

  /// Opaque black.
  constexpr Colour() = default;
  /// An opaque colour from `0xRRGGBB`.
  constexpr explicit Colour(std::uint32_t rgb)
      : red(static_cast<std::uint8_t>(rgb >> kRedShift)),
        green(static_cast<std::uint8_t>(rgb >> kGreenShift)),
        blue(static_cast<std::uint8_t>(rgb)) {}

  /// A colour from its four channels.
  static constexpr Colour Rgba(std::uint8_t red, std::uint8_t green,
                               std::uint8_t blue, std::uint8_t alpha) {
    Colour colour;
    colour.red = red;
    colour.green = green;
    colour.blue = blue;
    colour.alpha = alpha;
    return colour;
  }

  /// Whether every channel is equal.
  bool operator==(const Colour &) const = default;
};

/// One scalar value. An enum is held as its name.
using Scalar = std::variant<bool, std::int64_t, double, std::string, Colour>;

/// One key's value: a scalar, or a list of scalars.
struct Value {
  /// The value held.
  std::variant<bool, std::int64_t, double, std::string, Colour,
               std::vector<Scalar>>
      data;

  /// A bool value.
  static Value Bool(bool value) { return Value{value}; }
  /// An int64 value.
  static Value Int(std::int64_t value) { return Value{value}; }
  /// A double value.
  static Value Double(double value) { return Value{value}; }
  /// A string value.
  static Value String(std::string value) { return Value{std::move(value)}; }
  /// A colour value.
  static Value OfColour(Colour value) { return Value{value}; }
  /// A list value.
  static Value List(std::vector<Scalar> value) {
    return Value{std::move(value)};
  }

  /// Whether both hold the same value.
  bool operator==(const Value &) const = default;
};

/// What a key holds, apart from a list of it.
enum class Base : std::uint8_t {
  kBool,
  kInt,
  kDouble,
  kString,
  kEnum,
  kColour
};

/// A key's type: a scalar type, or a list of one, so that an empty list's
/// default still has an element type.
struct Kind {
  /// The scalar type, or the element type of a list.
  Base base = Base::kBool;
  /// Whether the key is a list of `base`.
  bool list = false;

  /// Whether both name the same type.
  bool operator==(const Kind &) const = default;
};

/// A key's place among the keys of a schema, in schema order. Groups have none.
using KeyId = std::size_t;

/// The `KeyId` of a path that names no key.
inline constexpr KeyId kNoKey = static_cast<KeyId>(-1);

/// The bytes a key or group is bound to within the root struct.
struct Member {
  /// The first byte, from the start of the root struct.
  std::size_t offset = 0;
  /// The number of bytes.
  std::size_t size = 0;

  /// Whether both name the same bytes.
  bool operator==(const Member &) const = default;
};

/// An int64's or a double's inclusive bounds.
template <typename V>
struct Range {
  /// The lowest value allowed.
  V min;
  /// The highest value allowed.
  V max;
};

/// A string's most bytes.
struct MaxLength {
  /// The most bytes.
  std::uint32_t bytes;
};

/// A list's most elements.
struct MaxCount {
  /// The most elements.
  std::uint32_t count;
};

/// The names an enum's values are written as, in the order they are given.
using EnumNames = std::vector<std::string>;

/// How `Convert` turns a value into another type.
enum class Conversion : std::uint8_t {
  kIntToDouble,
  kDoubleToInt,
  kToString,
  kStringToInt,
  kStringToDouble,
  kToList
};

/// Moves a node, a key or a group, to another path.
struct MoveOp {
  /// The path to move from.
  std::string from;
  /// The path to move to.
  std::string to;

  /// Whether both name the same move.
  bool operator==(const MoveOp &) const = default;
};
/// Removes a node.
struct DropOp {
  /// The path of the node.
  std::string path;

  /// Whether both name the same node.
  bool operator==(const DropOp &) const = default;
};
/// Replaces strings, as old name and new name.
struct MapEnumOp {
  /// The path of the string or list of strings.
  std::string path;
  /// The old and new name of each replacement.
  std::vector<std::pair<std::string, std::string>> map;

  /// Whether both name the same replacements.
  bool operator==(const MapEnumOp &) const = default;
};
/// Converts the value at a path to another type.
struct ConvertOp {
  /// The path of the value.
  std::string path;
  /// How to convert it.
  Conversion conversion = Conversion::kIntToDouble;

  /// Whether both name the same conversion.
  bool operator==(const ConvertOp &) const = default;
};

/// A migration operation. `Rename` is a `MoveOp`.
using MigrationOp = std::variant<MoveOp, DropOp, MapEnumOp, ConvertOp>;

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_TYPES_H_
