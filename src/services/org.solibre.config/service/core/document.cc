#include "document.h"

#include <kdl.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/names.h"
#include "core/schema.h"
#include "core/types.h"
#include "file/fixup.h"

namespace solibre::config {

namespace {

constexpr std::string_view kConfigName = "config";
constexpr std::string_view kSchemaProperty = "schema";

// The last top-level `config` node of a document, or none. `Document` is
// const or not.
template <typename Document>
auto *LastConfig(Document &document) {
  using Node =
      std::conditional_t<std::is_const_v<Document>, const kdl::Node, kdl::Node>;
  Node *found = nullptr;
  for (auto &node : document.nodes) {
    if (node.name == kConfigName) {
      found = &node;
    }
  }
  return found;
}

bool HasSchema(const kdl::Node &node, int version) {
  for (const auto &[name, value] : node.properties) {
    if (name == kSchemaProperty) {
      const auto *number = std::get_if<kdl::Number>(&value.data);
      return number != nullptr && number->is_integer &&
             ParseInteger(number->text) == version;
    }
  }
  return false;
}

kdl::Node ConfigWith(int version) {
  kdl::Node node;
  node.name = std::string(kConfigName);
  kdl::Number number;
  number.text = std::to_string(version);
  number.value = static_cast<double>(version);
  number.is_integer = true;
  kdl::Value value;
  value.data = number;
  node.properties.emplace_back(std::string(kSchemaProperty), value);
  node.has_children = true;
  return node;
}

kdl::Node *LastNamed(kdl::Node &parent, const std::string &name) {
  auto reversed = std::views::reverse(parent.children);
  const auto found = std::ranges::find(reversed, name, &kdl::Node::name);
  return found == reversed.end() ? nullptr : &*found;
}

// The names of a key's path.
std::vector<std::string> Parts(std::string_view path) {
  std::vector<std::string> parts;
  while (true) {
    const std::size_t slash = path.find('/');
    parts.emplace_back(path.substr(0, slash));
    if (slash == std::string_view::npos) {
      return parts;
    }
    path.remove_prefix(slash + 1);
  }
}

// Appends `node` to `parent`, which now has a children block.
kdl::Node &Append(kdl::Node &parent, kdl::Node node) {
  parent.has_children = true;
  parent.children.push_back(std::move(node));
  return parent.children.back();
}

// Writes `value` as the node of key `id`: the last node of its name replaced in
// place, or one appended, with the groups on the way made or, when a node
// there isn't a group, replaced.
void WriteKey(kdl::Document &document, const SchemaTree &tree, KeyId id,
              const Value &value) {
  const std::vector<std::string> parts = Parts(tree.Key(id).path);
  kdl::Node *at = &ConfigNode(document);
  for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
    kdl::Node *next = LastNamed(*at, parts[i]);
    if (next == nullptr) {
      next = &Append(*at, GroupNode(parts[i]));
    } else if (!IsGroupNode(*next)) {
      *next = GroupNode(parts[i]);
    }
    at = next;
  }
  kdl::Node node = KeyNode(parts.back(), value);
  if (kdl::Node *existing = LastNamed(*at, parts.back())) {
    *existing = std::move(node);
  } else {
    Append(*at, std::move(node));
  }
}

// The text of a problem of writing, as the log gives it.
Problem ProblemOf(const kdl::WriteError &error) {
  return Problem{.message = error.problem};
}

}  // namespace

std::expected<kdl::Document, Problem> CheckFile(std::string_view text,
                                                int version) {
  if (text.size() > kFileLimit) {
    return std::unexpected(Problem{.message = "too large"});
  }
  if (!IsUtf8(text)) {
    return std::unexpected(Problem{.message = "not UTF-8"});
  }
  auto parsed = kdl::Parse(text);
  if (!parsed.has_value()) {
    return std::unexpected(Problem{.message = parsed.error().Message()});
  }
  const kdl::Node *config = LastConfig(*parsed);
  if (config == nullptr || !HasSchema(*config, version)) {
    return std::unexpected(Problem{.message = "no config node"});
  }
  return std::move(*parsed);
}

kdl::Node &ConfigNode(kdl::Document &document) { return *LastConfig(document); }

const kdl::Node &ConfigNode(const kdl::Document &document) {
  return *LastConfig(document);
}

kdl::Document DefaultDocument(const SchemaTree &tree) {
  kdl::Document document;
  document.nodes.push_back(ConfigWith(tree.version));
  for (KeyId id = 0; id < tree.KeyCount(); ++id) {
    WriteKey(document, tree, id, tree.Key(id).default_value);
  }
  return document;
}

bool ApplyWrites(kdl::Document &document, const SchemaTree &tree,
                 const WrittenKeys &written, bool add_missing) {
  for (const auto &[id, value] : written) {
    WriteKey(document, tree, id, value);
  }
  if (!add_missing) {
    return false;
  }
  bool added = false;
  const EffectiveResult found = Effective(ConfigNode(document), tree);
  for (const std::string &path : found.missing) {
    const KeyId id = KeyIndex(tree, path);
    WriteKey(document, tree, id, tree.Key(id).default_value);
    added = true;
  }
  return added;
}

void Rebase(kdl::Document &document, const SchemaTree &tree,
            const WrittenKeys &written) {
  ApplyWrites(document, tree, written, false);
}

std::expected<std::string, Problem> Render(const kdl::Document &document,
                                           std::string_view app_id,
                                           std::string_view name) {
  const auto body = kdl::Write(document);
  if (!body.has_value()) {
    return std::unexpected(ProblemOf(body.error()));
  }
  std::string text = "// Written by the config service: ";
  text += app_id;
  text += ' ';
  text += name;
  text += ".\n// Comments are not kept.\n";
  text += *body;
  return text;
}

}  // namespace solibre::config
