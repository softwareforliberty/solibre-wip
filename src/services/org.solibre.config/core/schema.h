// The untyped schema, and the checks every schema and every value goes
// through. Pure; no system call.
#ifndef SOLIBRE_CONFIG_CORE_SCHEMA_H_
#define SOLIBRE_CONFIG_CORE_SCHEMA_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "types.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A string's most bytes when a key says none.
inline constexpr std::uint32_t kMaxStringBytes = 4096;

/// A key's constraints, untyped. `Range` bounds are in `int_min` and `int_max`
/// for an int64 and in `min` and `max` for a double.
struct Constraints {
  bool has_range = false;
  std::int64_t int_min = 0;
  std::int64_t int_max = 0;
  double min = 0;
  double max = 0;
  /// A string's most bytes: 4096 without a `MaxLength`.
  std::uint32_t max_length = kMaxStringBytes;
  /// A list's most elements.
  std::uint32_t max_count = 0;
  EnumNames enum_names;

  bool operator==(const Constraints &) const = default;
};

/// A key or a group of a schema.
struct KeySpec {
  std::string name;
  /// The names from the top joined by `/`.
  std::string path;
  unsigned depth = 0;
  bool is_group = false;
  Kind kind;
  Constraints constraints;
  Value default_value;
  /// Set by `Build()` only; a schema decoded from the wire has none.
  Member member;

  bool operator==(const KeySpec &) const = default;
};

/// `MigrateFrom(from, ops)`: the step from version `from`.
struct MigrationStep {
  int from = 0;
  std::vector<MigrationOp> ops;

  bool operator==(const MigrationStep &) const = default;
};

/// A schema as the library builds it and the service decodes it: its version,
/// its keys and groups in schema order (preorder, each with its depth), and
/// its migration steps sorted by `from`.
struct SchemaTree {
  int version = 0;
  std::vector<KeySpec> entries;
  /// The entry of each key, by `KeyId`; kept by `Add`.
  std::vector<std::size_t> key_entries;
  std::vector<MigrationStep> steps;

  /// Appends an entry, giving a key the next `KeyId`.
  void Add(KeySpec spec) {
    if (!spec.is_group) {
      key_entries.push_back(entries.size());
    }
    entries.push_back(std::move(spec));
  }
  [[nodiscard]] std::size_t KeyCount() const { return key_entries.size(); }
  [[nodiscard]] const KeySpec &Key(KeyId id) const {
    return entries[key_entries[id]];
  }

  bool operator==(const SchemaTree &) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Applies the spec's Schema rules in order, 1 to 7. The message names the key
/// path and the rule, or `schema` for a rule about the whole of it.
std::expected<void, Error> Check(const SchemaTree &tree);

/// R38's comparison: the same keys, types and constraints, ignoring defaults
/// and migrations.
bool SameShape(const SchemaTree &a, const SchemaTree &b);

/// The `KeyId` of the key at `path`, or `kNoKey` for a group or no entry.
KeyId KeyIndex(const SchemaTree &tree, std::string_view path);

/// Whether a scalar is of the base's type, whatever its constraints. A string
/// holds an enum's name.
bool ScalarHasBase(Base base, const Scalar &scalar);

/// Whether `value` is a valid value of the key `spec`: of its type and within
/// its constraints. A group has none.
bool IsValid(const KeySpec &spec, const Value &value);

/// The bytes of the schema on the wire, which rule 7 limits: a header of the
/// version, the entries and the steps (2 bytes each); each entry a depth and a
/// kind (1 byte each) and its name (a 2-byte length and the bytes), and for a
/// key a flag byte, the range (16 bytes) when it has one and is of a number,
/// the most bytes of a string (4), the most elements of a list (2), the names
/// of an enum (a 2-byte count and each name as a name) and its default, as
/// `EncodedSize` has it; each step its `from` and its operation count (2 bytes
/// each) and each operation a tag byte and its strings and counts.
std::size_t EncodedSchemaSize(const SchemaTree &tree);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_SCHEMA_H_
