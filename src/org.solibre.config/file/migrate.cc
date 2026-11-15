#include "migrate.h"

#include <kdl.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/schema.h"
#include "core/types.h"
#include "fixup.h"

namespace solibre::config {

namespace {

using Path = std::vector<std::string>;

Path Split(std::string_view path) {
  Path names;
  while (true) {
    const std::size_t slash = path.find('/');
    names.emplace_back(path.substr(0, slash));
    if (slash == std::string_view::npos) {
      return names;
    }
    path.remove_prefix(slash + 1);
  }
}

// The place of the last child of `parent` named `name`.
std::optional<std::size_t> LastIndex(const kdl::Node &parent,
                                     const std::string &name) {
  for (std::size_t i = parent.children.size(); i > 0; --i) {
    if (parent.children[i - 1].name == name) {
      return i - 1;
    }
  }
  return std::nullopt;
}

// The group that holds the node `path` names, reached through the last node
// of each name; null when a node on the way is missing or isn't a group.
kdl::Node *HolderOf(kdl::Node &root, const Path &path) {
  kdl::Node *at = &root;
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    const std::optional<std::size_t> next = LastIndex(*at, path[i]);
    if (!next || !IsGroupNode(at->children[*next])) {
      return nullptr;
    }
    at = &at->children[*next];
  }
  return at;
}

// Where the last node of the name `path` ends in sits.
struct Place {
  kdl::Node *holder = nullptr;
  std::size_t at = 0;
};

std::optional<Place> Locate(kdl::Node &root, const Path &path) {
  kdl::Node *holder = HolderOf(root, path);
  if (holder == nullptr) {
    return std::nullopt;
  }
  const std::optional<std::size_t> at = LastIndex(*holder, path.back());
  if (!at) {
    return std::nullopt;
  }
  return Place{.holder = holder, .at = *at};
}

// Takes the node at `place` out of its group.
kdl::Node Take(const Place &place) {
  std::vector<kdl::Node> &children = place.holder->children;
  kdl::Node taken = std::move(children[place.at]);
  children.erase(children.begin() + static_cast<std::ptrdiff_t>(place.at));
  return taken;
}

kdl::Node *Find(kdl::Node &root, const Path &path) {
  const std::optional<Place> place = Locate(root, path);
  return place ? &place->holder->children[place->at] : nullptr;
}

// Removes the last node of the name `path` ends in, when there is one.
void Remove(kdl::Node &root, const Path &path) {
  if (const std::optional<Place> place = Locate(root, path)) {
    static_cast<void>(Take(*place));
  }
}

// Whether the groups of `path` can be made or are there: no node on the way
// is anything but a group.
bool CanReach(kdl::Node &root, const Path &path) {
  kdl::Node *at = &root;
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    const std::optional<std::size_t> next = LastIndex(*at, path[i]);
    if (!next) {
      return true;
    }
    if (!IsGroupNode(at->children[*next])) {
      return false;
    }
    at = &at->children[*next];
  }
  return true;
}

// The group that holds `path`'s last name, made along the way.
kdl::Node &MakeHolder(kdl::Node &root, const Path &path) {
  kdl::Node *at = &root;
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    std::optional<std::size_t> next = LastIndex(*at, path[i]);
    if (!next) {
      at->children.push_back(GroupNode(path[i]));
      next = at->children.size() - 1;
    }
    at = &at->children[*next];
  }
  return *at;
}

// A source that holds nothing is nothing to do, and no failure.
bool Rename(kdl::Node &root, const MoveOp &op) {
  const Path from = Split(op.from);
  const Path to = Split(op.to);
  const std::optional<Place> source = Locate(root, from);
  if (!source) {
    return true;
  }
  if (!CanReach(root, to)) {
    return false;
  }
  kdl::Node moved = Take(*source);
  kdl::Node &holder = MakeHolder(root, to);
  if (const auto replaced = LastIndex(holder, to.back())) {
    holder.children.erase(holder.children.begin() +
                          static_cast<std::ptrdiff_t>(*replaced));
  }
  moved.name = to.back();
  holder.children.push_back(std::move(moved));
  return true;
}

bool Drop(kdl::Node &root, const DropOp &op) {
  Remove(root, Split(op.path));
  return true;
}

bool MapEnum(kdl::Node &root, const MapEnumOp &op) {
  kdl::Node *node = Find(root, Split(op.path));
  if (node == nullptr) {
    return true;
  }
  const bool all_strings =
      std::ranges::all_of(node->arguments, [](const kdl::Value &argument) {
        return std::holds_alternative<std::string>(argument.data);
      });
  if (!all_strings) {
    return false;
  }
  for (kdl::Value &argument : node->arguments) {
    auto &text = std::get<std::string>(argument.data);
    const auto mapped = std::ranges::find(
        op.map, text, &std::pair<std::string, std::string>::first);
    if (mapped != op.map.end()) {
      text = mapped->second;
    }
  }
  return true;
}

kdl::Value NumberOf(std::string text, double value, bool is_integer) {
  return kdl::Value{.data = kdl::Number{.text = std::move(text),
                                        .value = value,
                                        .is_integer = is_integer},
                    .type = std::nullopt};
}

kdl::Value IntegerValue(std::int64_t value) {
  return NumberOf(std::to_string(value), static_cast<double>(value), true);
}

kdl::Value DoubleValue(double value) {
  return NumberOf(DoubleText(value), value, false);
}

// 2^63, the first double past int64.
constexpr double kInt64Bound = 9223372036854775808.0;

std::optional<kdl::Value> IntToDouble(const kdl::Value &argument) {
  const auto *number = std::get_if<kdl::Number>(&argument.data);
  if (number == nullptr || !number->is_integer) {
    return std::nullopt;
  }
  const std::optional<std::int64_t> parsed = ParseInteger(number->text);
  if (!parsed) {
    return std::nullopt;
  }
  return DoubleValue(static_cast<double>(*parsed));
}

// A double becomes an int64 rounded half away from zero; an integer of the
// file stays as it is.
std::optional<kdl::Value> DoubleToInt(const kdl::Value &argument) {
  const auto *number = std::get_if<kdl::Number>(&argument.data);
  if (number == nullptr) {
    return std::nullopt;
  }
  if (number->is_integer) {
    const std::optional<std::int64_t> parsed = ParseInteger(number->text);
    return parsed ? std::optional(IntegerValue(*parsed)) : std::nullopt;
  }
  const double rounded = std::round(number->value);
  if (!std::isfinite(rounded) || rounded >= kInt64Bound ||
      rounded < -kInt64Bound) {
    return std::nullopt;
  }
  return IntegerValue(static_cast<std::int64_t>(rounded));
}

// A bool, an integer or a double as the file writes it.
std::optional<kdl::Value> ToString(const kdl::Value &argument) {
  std::string text;
  if (const auto *flag = std::get_if<bool>(&argument.data)) {
    text = *flag ? "#true" : "#false";
  } else if (const auto *number = std::get_if<kdl::Number>(&argument.data)) {
    if (number->is_integer) {
      const std::optional<std::int64_t> parsed = ParseInteger(number->text);
      if (!parsed) {
        return std::nullopt;
      }
      text = std::to_string(*parsed);
    } else {
      text = DoubleText(number->value);
    }
  } else {
    return std::nullopt;
  }
  return kdl::Value{.data = std::move(text), .type = std::nullopt};
}

std::optional<kdl::Value> StringToInt(const kdl::Value &argument) {
  const auto *text = std::get_if<std::string>(&argument.data);
  if (text == nullptr) {
    return std::nullopt;
  }
  std::string_view digits = *text;
  if (digits.starts_with('+') && digits.size() > 1 && digits[1] != '-') {
    digits.remove_prefix(1);
  }
  std::int64_t parsed = 0;
  const auto result =
      std::from_chars(digits.data(), digits.data() + digits.size(), parsed);
  if (result.ec != std::errc() || result.ptr != digits.data() + digits.size()) {
    return std::nullopt;
  }
  return IntegerValue(parsed);
}

std::optional<kdl::Value> StringToDouble(const kdl::Value &argument) {
  const auto *text = std::get_if<std::string>(&argument.data);
  if (text == nullptr || text->empty() ||
      text->find('\0') != std::string::npos ||
      std::isspace(static_cast<unsigned char>(text->front())) != 0) {
    return std::nullopt;
  }
  char *end = nullptr;
  const double parsed = std::strtod(text->c_str(), &end);
  if (*end != '\0' || !std::isfinite(parsed)) {
    return std::nullopt;
  }
  return DoubleValue(parsed);
}

// A conversion of one argument, or nothing when the value isn't the
// conversion's source type or the row says it fails.
std::optional<kdl::Value> Converted(Conversion conversion,
                                    const kdl::Value &argument) {
  switch (conversion) {
    case Conversion::kIntToDouble:
      return IntToDouble(argument);
    case Conversion::kDoubleToInt:
      return DoubleToInt(argument);
    case Conversion::kToString:
      return ToString(argument);
    case Conversion::kStringToInt:
      return StringToInt(argument);
    case Conversion::kStringToDouble:
      return StringToDouble(argument);
    case Conversion::kToList:
      return argument;
  }
  return std::nullopt;
}

bool Convert(kdl::Node &root, const ConvertOp &op) {
  kdl::Node *node = Find(root, Split(op.path));
  if (node == nullptr) {
    return true;
  }
  if (node->arguments.size() != 1 || node->has_children ||
      !node->properties.empty()) {
    return false;
  }
  std::optional<kdl::Value> converted =
      Converted(op.conversion, node->arguments.front());
  if (!converted) {
    return false;
  }
  node->arguments.front() = std::move(*converted);
  return true;
}

// What an operation is called, and the path it works at.
struct Named {
  std::string operation;
  std::string path;
};

Named NameOf(const MigrationOp &op) {
  return std::visit(
      [](const auto &held) -> Named {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (std::is_same_v<Held, MoveOp>) {
          return {.operation = "Rename", .path = held.to};
        } else if constexpr (std::is_same_v<Held, DropOp>) {
          return {.operation = "Drop", .path = held.path};
        } else if constexpr (std::is_same_v<Held, MapEnumOp>) {
          return {.operation = "MapEnum", .path = held.path};
        } else {
          return {.operation = "Convert", .path = held.path};
        }
      },
      op);
}

bool Apply(kdl::Node &root, const MigrationOp &op) {
  return std::visit(
      [&root](const auto &held) {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (std::is_same_v<Held, MoveOp>) {
          return Rename(root, held);
        } else if constexpr (std::is_same_v<Held, DropOp>) {
          return Drop(root, held);
        } else if constexpr (std::is_same_v<Held, MapEnumOp>) {
          return MapEnum(root, held);
        } else {
          return Convert(root, held);
        }
      },
      op);
}

// Runs one operation. A failure leaves the keys it touches to take their
// defaults (R35): a failed `Rename` leaves its source where it is, as an
// unknown node, and any other failed operation removes its node.
void Run(kdl::Node &root, const MigrationOp &op,
         std::vector<MigrationFailure> &failures) {
  if (Apply(root, op)) {
    return;
  }
  const Named named = NameOf(op);
  failures.push_back({.operation = named.operation, .path = named.path});
  if (!std::holds_alternative<MoveOp>(op)) {
    Remove(root, Split(named.path));
  }
}

// The steps R34 runs from `stored`: those from it upwards, in order, when
// the first is its own; none otherwise.
std::vector<const MigrationStep *> ChainFrom(const SchemaTree &tree,
                                             int stored) {
  std::vector<const MigrationStep *> chain;
  for (const MigrationStep &step : tree.steps) {
    if (step.from >= stored) {
      chain.push_back(&step);
    }
  }
  std::ranges::sort(chain, {}, &MigrationStep::from);
  if (!chain.empty() && chain.front()->from != stored) {
    chain.clear();
  }
  return chain;
}

// Sets the `schema` property to `version`, keeping its place.
void SetSchema(kdl::Node &config, int version) {
  kdl::Value value = NumberOf(std::to_string(version), version, true);
  const auto found = std::ranges::find(
      config.properties, "schema", &std::pair<std::string, kdl::Value>::first);
  if (found == config.properties.end()) {
    config.properties.emplace_back("schema", std::move(value));
  } else {
    found->second = std::move(value);
  }
}

}  // namespace

MigrateResult Migrate(kdl::Document source, const SchemaTree &tree,
                      int stored) {
  MigrateResult result{
      .document = std::move(source), .failures = {}, .no_step = false};
  const auto config = std::ranges::find(result.document.nodes.rbegin(),
                                        result.document.nodes.rend(), "config",
                                        &kdl::Node::name);
  const std::vector<const MigrationStep *> chain = ChainFrom(tree, stored);
  if (config == result.document.nodes.rend() || chain.empty()) {
    result.no_step = true;
    return result;
  }
  for (const MigrationStep *step : chain) {
    for (const MigrationOp &op : step->ops) {
      Run(*config, op, result.failures);
    }
  }
  SetSchema(*config, tree.version);
  return result;
}

}  // namespace solibre::config
