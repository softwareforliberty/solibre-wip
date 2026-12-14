// The config file's side of the type table: reading a key from its node, the
// effective values of a `config` node, and the nodes and text the service
// writes. Pure; no system call.
#ifndef SOLIBRE_CONFIG_FILE_FIXUP_H_
#define SOLIBRE_CONFIG_FILE_FIXUP_H_

#include <kdl.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

enum class ReadState { kValid, kMissing, kInvalid };

/// What `ReadKey` found. `value` is meaningful only when `state` is `kValid`.
struct ReadResult {
  ReadState state = ReadState::kMissing;
  Value value;
};

/// What `Effective` found for a schema's keys.
struct EffectiveResult {
  /// Each key's stored value when valid, its default otherwise.
  Values values;
  /// The key paths whose node is invalid, in schema order (R26).
  std::vector<std::string> invalid;
  /// The key paths with no node, in schema order, those of a missing group
  /// included (R25).
  std::vector<std::string> missing;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Reads one key from its node, or from none: valid with its value, missing,
/// or invalid by its shape, type or constraints. Type annotations are
/// ignored.
ReadResult ReadKey(const KeySpec &spec, const kdl::Node *node);

/// The last of `parent`'s children named `name`, or null (R29).
const kdl::Node *LastChild(const kdl::Node &parent, std::string_view name);

/// Whether a node is a group's: a children block and no argument or property.
bool IsGroupNode(const kdl::Node &node);

/// The effective values of a `config` node, read through the last node of
/// each name (R29). A group whose node isn't a group makes every key in it
/// invalid.
EffectiveResult Effective(const kdl::Node &config, const SchemaTree &tree);

/// The node the service writes for a key: one argument per element of a list,
/// else one, with no properties, children or annotation.
kdl::Node KeyNode(const std::string &name, const Value &value);

/// The node the service writes for a group, with no children yet.
kdl::Node GroupNode(const std::string &name);

/// An integer as KDL writes it (decimal, hex, octal or binary, with `_`
/// between digits) as an int64 with every digit kept, or nothing when it
/// doesn't fit or isn't one.
std::optional<std::int64_t> ParseInteger(std::string_view text);

/// The int64 an argument holds when it is an integer that fits, else nothing.
std::optional<std::int64_t> IntegerArgument(const kdl::Value &argument);

/// A double in the shortest form that reads back as the same value, with a `.`
/// or an exponent.
std::string DoubleText(double value);

/// A value as the file writes its arguments: what the probe prints. Empty for
/// an empty list, and for a string that isn't UTF-8.
std::string ValueText(const Value &value);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_FILE_FIXUP_H_
