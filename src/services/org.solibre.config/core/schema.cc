#include "schema.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <numeric>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "names.h"
#include "types.h"
#include "values.h"

namespace solibre::config {

namespace {

constexpr int kMaxVersion = 65535;
constexpr std::size_t kMaxEntries = 512;
constexpr unsigned kMaxDepth = 8;
constexpr std::uint32_t kMaxListCount = 256;
constexpr std::size_t kMaxEnumNames = 64;
constexpr std::size_t kSchemaLimit = std::size_t{32} * 1024;

// The rule numbers of the spec's Schema rules.
constexpr int kVersionRule = 1;
constexpr int kNameRule = 2;
constexpr int kSizeRule = 3;
constexpr int kLimitRule = 4;
constexpr int kDefaultRule = 5;
constexpr int kStepRule = 6;
constexpr int kEncodedRule = 7;

// The path of a rule about the schema as a whole.
constexpr const char *kWhole = "schema";

using Checked = std::expected<void, Error>;

std::unexpected<Error> Broken(const std::string &path, int rule,
                              const std::string &problem) {
  return std::unexpected(Error{
      .refusal = Refusal::kInvalidSchema,
      .message = path + ": rule " + std::to_string(rule) + ": " + problem});
}

// Whether the key names a number: an int64 or a double, not an enum or the
// like.
bool HasRange(const KeySpec &spec) {
  return spec.kind.base == Base::kInt || spec.kind.base == Base::kDouble;
}

// Whether the bytes of two members overlap. A member of no size is unbound.
bool Overlap(const Member &a, const Member &b) {
  if (a.size == 0 || b.size == 0) {
    return false;
  }
  return a.offset < b.offset + b.size && b.offset < a.offset + a.size;
}

// Rule 2: each name follows the key name rule and is unique among its
// siblings, and no member is bound twice. A group holds the members of its
// keys and groups, so groups and keys are compared only with their own kind,
// and a group never with those that hold it.
Checked CheckNames(const SchemaTree &tree) {
  std::set<std::string> paths;
  for (std::size_t i = 0; i < tree.entries.size(); ++i) {
    const KeySpec &spec = tree.entries[i];
    if (!IsKeyName(spec.name)) {
      return Broken(spec.path, kNameRule, "the name is not a key name");
    }
    if (!paths.insert(spec.path).second) {
      return Broken(spec.path, kNameRule, "the name is used twice");
    }
    const auto earlier = tree.entries.begin() + static_cast<std::ptrdiff_t>(i);
    if (std::any_of(tree.entries.begin(), earlier,
                    [&spec](const KeySpec &other) {
                      return other.is_group == spec.is_group &&
                             !spec.path.starts_with(other.path + '/') &&
                             Overlap(other.member, spec.member);
                    })) {
      return Broken(spec.path, kNameRule, "the member is bound twice");
    }
  }
  return {};
}

// Rule 3: at most 512 keys and groups, nested at most 8 deep.
Checked CheckSize(const SchemaTree &tree) {
  if (tree.entries.size() > kMaxEntries) {
    return Broken(kWhole, kSizeRule, "more than 512 keys and groups");
  }
  for (const KeySpec &spec : tree.entries) {
    if (spec.depth >= kMaxDepth) {
      return Broken(spec.path, kSizeRule, "nested more than 8 deep");
    }
  }
  return {};
}

// Whether a key's range, when it has one, is finite and not upside down.
bool RangeSound(const KeySpec &spec) {
  const Constraints &limits = spec.constraints;
  if (spec.kind.base == Base::kInt) {
    return limits.int_min <= limits.int_max;
  }
  return std::isfinite(limits.min) && std::isfinite(limits.max) &&
         limits.min <= limits.max;
}

// Rule 4 for the names of an enum key.
Checked CheckEnumNames(const KeySpec &spec) {
  const Constraints &limits = spec.constraints;
  if (limits.enum_names.empty() || limits.enum_names.size() > kMaxEnumNames) {
    return Broken(spec.path, kLimitRule,
                  "OneOf has no entries or more than 64");
  }
  std::set<std::string> seen;
  for (const std::string &name : limits.enum_names) {
    if (!IsKeyName(name) || !seen.insert(name).second) {
      return Broken(
          spec.path, kLimitRule,
          "OneOf name '" + name + "' is not a key name or is used twice");
    }
  }
  return {};
}

// Rule 4 for the string length and list count of a key.
Checked CheckSizes(const KeySpec &spec) {
  const Constraints &limits = spec.constraints;
  if (spec.kind.base == Base::kString &&
      (limits.max_length < 1 || limits.max_length > kMaxStringBytes)) {
    return Broken(spec.path, kLimitRule, "MaxLength is outside 1 to 4096");
  }
  if (spec.kind.list &&
      (limits.max_count < 1 || limits.max_count > kMaxListCount)) {
    return Broken(spec.path, kLimitRule, "MaxCount is outside 1 to 256");
  }
  return {};
}

// Rule 4 for one key: its range, string length, list count and enum names.
Checked CheckLimits(const KeySpec &spec) {
  if (spec.is_group) {
    return {};
  }
  if (HasRange(spec) && spec.constraints.has_range && !RangeSound(spec)) {
    return Broken(spec.path, kLimitRule,
                  "the Range is not finite or min exceeds max");
  }
  if (Checked sizes = CheckSizes(spec); !sizes.has_value()) {
    return sizes;
  }
  return spec.kind.base == Base::kEnum ? CheckEnumNames(spec) : Checked{};
}

// Runs a check of one entry over each entry in order, and gives the first
// failure.
template <typename Rule>
Checked CheckEach(const SchemaTree &tree, Rule check) {
  for (const KeySpec &spec : tree.entries) {
    if (Checked checked = check(spec); !checked.has_value()) {
      return checked;
    }
  }
  return {};
}

// Rule 5: each default is a valid value.
Checked CheckDefault(const KeySpec &spec) {
  if (!spec.is_group && !IsValid(spec, spec.default_value)) {
    return Broken(spec.path, kDefaultRule, "the default is not a valid value");
  }
  return {};
}

// Rule 6 for one path of an operation: a key path of at most 8 names.
Checked CheckPath(const std::string &where, const std::string &path) {
  if (!IsKeyPath(path)) {
    return Broken(where, kStepRule, "'" + path + "' is not a key path");
  }
  return {};
}

Checked CheckOp(const std::string &where, const MigrationOp &op) {
  if (const auto *move = std::get_if<MoveOp>(&op)) {
    const Checked from = CheckPath(where, move->from);
    return from.has_value() ? CheckPath(where, move->to) : from;
  }
  if (const auto *drop = std::get_if<DropOp>(&op)) {
    return CheckPath(where, drop->path);
  }
  if (const auto *map = std::get_if<MapEnumOp>(&op)) {
    return CheckPath(where, map->path);
  }
  return CheckPath(where, std::get<ConvertOp>(op).path);
}

// Rule 6: each step has an `n` from 1 to below the version, used once, and
// operations whose paths are key paths.
Checked CheckSteps(const SchemaTree &tree) {
  std::set<int> seen;
  for (const MigrationStep &step : tree.steps) {
    const std::string where = "MigrateFrom(" + std::to_string(step.from) + ")";
    if (step.from < 1 || step.from >= tree.version ||
        !seen.insert(step.from).second) {
      return Broken(where, kStepRule, "n is out of range or used twice");
    }
    for (const MigrationOp &op : step.ops) {
      if (Checked checked = CheckOp(where, op); !checked.has_value()) {
        return checked;
      }
    }
  }
  return {};
}

// The wire sizes of the schema's parts.
constexpr std::size_t kHeaderBytes = 6;
constexpr std::size_t kEntryBytes = 2;
constexpr std::size_t kStringHeadBytes = 2;
constexpr std::size_t kFlagBytes = 1;
constexpr std::size_t kRangeBytes = 16;
constexpr std::size_t kMaxLengthBytes = 4;
constexpr std::size_t kMaxCountBytes = 2;
constexpr std::size_t kCountBytes = 2;
constexpr std::size_t kStepBytes = 4;
constexpr std::size_t kTagBytes = 1;
constexpr std::size_t kConversionBytes = 1;

std::size_t StringSize(const std::string &text) {
  return kStringHeadBytes + text.size();
}

std::size_t EntrySize(const KeySpec &spec) {
  std::size_t size = kEntryBytes + StringSize(spec.name);
  if (spec.is_group) {
    return size;
  }
  const Constraints &limits = spec.constraints;
  size += kFlagBytes + EncodedSize(spec.default_value);
  size += limits.has_range && HasRange(spec) ? kRangeBytes : 0;
  size += spec.kind.base == Base::kString ? kMaxLengthBytes : 0;
  size += spec.kind.list ? kMaxCountBytes : 0;
  if (spec.kind.base == Base::kEnum) {
    size = std::accumulate(limits.enum_names.begin(), limits.enum_names.end(),
                           size + kCountBytes,
                           [](std::size_t sum, const std::string &name) {
                             return sum + StringSize(name);
                           });
  }
  return size;
}

std::size_t OpSize(const MigrationOp &op) {
  struct Sizes {
    std::size_t operator()(const MoveOp &move) const {
      return kTagBytes + StringSize(move.from) + StringSize(move.to);
    }
    std::size_t operator()(const DropOp &drop) const {
      return kTagBytes + StringSize(drop.path);
    }
    std::size_t operator()(const MapEnumOp &map) const {
      return std::accumulate(map.map.begin(), map.map.end(),
                             kTagBytes + StringSize(map.path) + kCountBytes,
                             [](std::size_t sum, const auto &pair) {
                               return sum + StringSize(pair.first) +
                                      StringSize(pair.second);
                             });
    }
    std::size_t operator()(const ConvertOp &convert) const {
      return kTagBytes + StringSize(convert.path) + kConversionBytes;
    }
  };
  return std::visit(Sizes{}, op);
}

bool IntWithin(const Constraints &limits, std::int64_t held) {
  return !limits.has_range ||
         (held >= limits.int_min && held <= limits.int_max);
}

bool DoubleWithin(const Constraints &limits, double held) {
  return std::isfinite(held) &&
         (!limits.has_range || (held >= limits.min && held <= limits.max));
}

// Whether a scalar of the key's base type meets the key's constraints.
bool ScalarWithinLimits(const KeySpec &spec, const Scalar &scalar) {
  const Constraints &limits = spec.constraints;
  switch (spec.kind.base) {
    case Base::kBool:
    case Base::kColour:
      return true;
    case Base::kInt:
      return IntWithin(limits, std::get<std::int64_t>(scalar));
    case Base::kDouble:
      return DoubleWithin(limits, std::get<double>(scalar));
    case Base::kString: {
      const auto &held = std::get<std::string>(scalar);
      return held.size() <= limits.max_length && IsUtf8(held);
    }
    case Base::kEnum:
      return std::ranges::find(limits.enum_names,
                               std::get<std::string>(scalar)) !=
             limits.enum_names.end();
  }
  return false;
}

bool ScalarValid(const KeySpec &spec, const Scalar &scalar) {
  return ScalarHasBase(spec.kind.base, scalar) &&
         ScalarWithinLimits(spec, scalar);
}

// A value is valid when a key that is no list holds a valid scalar, or a list
// key holds a list of at most its count of valid ones.
class Validity {
 public:
  explicit Validity(const KeySpec *spec) : spec_(spec) {}

  template <typename Held>
  bool operator()(const Held &scalar) const {
    return !spec_->kind.list && ScalarValid(*spec_, Scalar(scalar));
  }

  bool operator()(const std::vector<Scalar> &list) const {
    return spec_->kind.list && list.size() <= spec_->constraints.max_count &&
           std::ranges::all_of(list, [this](const Scalar &element) {
             return ScalarValid(*spec_, element);
           });
  }

 private:
  const KeySpec *spec_;
};

}  // namespace

bool ScalarHasBase(Base base, const Scalar &scalar) {
  switch (base) {
    case Base::kBool:
      return std::holds_alternative<bool>(scalar);
    case Base::kInt:
      return std::holds_alternative<std::int64_t>(scalar);
    case Base::kDouble:
      return std::holds_alternative<double>(scalar);
    case Base::kString:
    case Base::kEnum:
      return std::holds_alternative<std::string>(scalar);
    case Base::kColour:
      return std::holds_alternative<Colour>(scalar);
  }
  return false;
}

bool IsValid(const KeySpec &spec, const Value &value) {
  return !spec.is_group && std::visit(Validity(&spec), value.data);
}

std::size_t EncodedSchemaSize(const SchemaTree &tree) {
  std::size_t size =
      std::accumulate(tree.entries.begin(), tree.entries.end(), kHeaderBytes,
                      [](std::size_t sum, const KeySpec &spec) {
                        return sum + EntrySize(spec);
                      });
  for (const MigrationStep &step : tree.steps) {
    size = std::accumulate(step.ops.begin(), step.ops.end(), size + kStepBytes,
                           [](std::size_t sum, const MigrationOp &op) {
                             return sum + OpSize(op);
                           });
  }
  return size;
}

Checked Check(const SchemaTree &tree) {
  if (tree.version < 1 || tree.version > kMaxVersion) {
    return Broken(kWhole, kVersionRule, "the version is outside 1 to 65535");
  }
  if (Checked names = CheckNames(tree); !names.has_value()) {
    return names;
  }
  if (Checked size = CheckSize(tree); !size.has_value()) {
    return size;
  }
  if (Checked limits = CheckEach(tree, CheckLimits); !limits.has_value()) {
    return limits;
  }
  if (Checked defaults = CheckEach(tree, CheckDefault); !defaults.has_value()) {
    return defaults;
  }
  if (Checked steps = CheckSteps(tree); !steps.has_value()) {
    return steps;
  }
  if (EncodedSchemaSize(tree) > kSchemaLimit) {
    return Broken(kWhole, kEncodedRule, "larger than 32 KiB encoded");
  }
  return {};
}

bool SameShape(const SchemaTree &a, const SchemaTree &b) {
  return std::ranges::equal(
      a.entries, b.entries, [](const KeySpec &left, const KeySpec &right) {
        return left.path == right.path && left.depth == right.depth &&
               left.is_group == right.is_group && left.kind == right.kind &&
               left.constraints == right.constraints;
      });
}

KeyId KeyIndex(const SchemaTree &tree, std::string_view path) {
  for (KeyId id = 0; id < tree.KeyCount(); ++id) {
    if (tree.Key(id).path == path) {
      return id;
    }
  }
  return kNoKey;
}

}  // namespace solibre::config
