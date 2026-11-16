// The config library's vocabulary: what the public header re-exports and the
// untyped engine, the protocol and the server share. Pure; no system call.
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

enum class Scope { kEdition, kMachine };

enum class Refusal { kInvalidName, kInvalidSchema, kNotPermitted, kLimit };

struct Error {
  Refusal refusal = Refusal::kInvalidName;
  std::string message;
};

/// Where the red and the green channel sit in a `0xRRGGBB`.
inline constexpr unsigned kRedShift = 16;
inline constexpr unsigned kGreenShift = 8;

/// The alpha of a colour with none given.
inline constexpr std::uint8_t kOpaque = 255;

/// An 8-bit red, green, blue and alpha colour. `Colour{0xRRGGBB}` is opaque.
struct Colour {
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
  std::uint8_t alpha = kOpaque;

  constexpr Colour() = default;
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

  bool operator==(const Colour &) const = default;
};

/// One scalar value. An enum is held as its name.
using Scalar = std::variant<bool, std::int64_t, double, std::string, Colour>;

/// One key's value: a scalar, or a list of scalars.
struct Value {
  std::variant<bool, std::int64_t, double, std::string, Colour,
               std::vector<Scalar>>
      data;

  static Value Bool(bool value) { return Value{value}; }
  static Value Int(std::int64_t value) { return Value{value}; }
  static Value Double(double value) { return Value{value}; }
  static Value String(std::string value) { return Value{std::move(value)}; }
  static Value OfColour(Colour value) { return Value{value}; }
  static Value List(std::vector<Scalar> value) {
    return Value{std::move(value)};
  }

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
  Base base = Base::kBool;
  bool list = false;

  bool operator==(const Kind &) const = default;
};

/// A key's place among the keys of a schema, in schema order. Groups have none.
using KeyId = std::size_t;

/// The `KeyId` of a path that names no key.
inline constexpr KeyId kNoKey = static_cast<KeyId>(-1);

/// The bytes a key or group is bound to within the root struct.
struct Member {
  std::size_t offset = 0;
  std::size_t size = 0;

  bool operator==(const Member &) const = default;
};

/// An int64's or a double's inclusive bounds.
template <typename V>
struct Range {
  V min;
  V max;
};

/// A string's most bytes.
struct MaxLength {
  std::uint32_t bytes;
};

/// A list's most elements.
struct MaxCount {
  std::uint32_t count;
};

/// The names an enum's values are written as, in the order they are given.
using EnumNames = std::vector<std::string>;

enum class Conversion : std::uint8_t {
  kIntToDouble,
  kDoubleToInt,
  kToString,
  kStringToInt,
  kStringToDouble,
  kToList
};

struct MoveOp {
  std::string from;
  std::string to;

  bool operator==(const MoveOp &) const = default;
};
struct DropOp {
  std::string path;

  bool operator==(const DropOp &) const = default;
};
struct MapEnumOp {
  std::string path;
  std::vector<std::pair<std::string, std::string>> map;

  bool operator==(const MapEnumOp &) const = default;
};
struct ConvertOp {
  std::string path;
  Conversion conversion = Conversion::kIntToDouble;

  bool operator==(const ConvertOp &) const = default;
};

/// A migration operation. `Rename` is a `MoveOp`.
using MigrationOp = std::variant<MoveOp, DropOp, MapEnumOp, ConvertOp>;

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_TYPES_H_
