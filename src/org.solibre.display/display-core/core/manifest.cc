#include "manifest.h"

#include <kdl.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <variant>

#include "scene/menus.h"

namespace solibre::display {

namespace {

constexpr std::size_t kMaxName = 64;
constexpr std::size_t kMaxFile = 255;
constexpr std::array<std::string_view, 3> kRequired{"id", "name", "entry"};
constexpr std::array<std::string_view, 4> kKnown{"id", "name", "entry", "icon"};

std::unexpected<std::string> Problem(std::string_view text) {
  return std::unexpected(std::string(text));
}

bool IsLabel(std::string_view label) {
  if (label.empty() || label.front() == '-' || label.back() == '-') {
    return false;
  }
  char previous = '\0';
  for (const char each : label) {
    const bool word =
        (each >= 'a' && each <= 'z') || (each >= '0' && each <= '9');
    if (!word && (each != '-' || previous == '-')) {
      return false;
    }
    previous = each;
  }
  return true;
}

bool IsFileName(std::string_view name) {
  return !name.empty() && name.size() <= kMaxFile && name != "." &&
         name != ".." && name.find('/') == std::string_view::npos;
}

bool IsName(std::string_view name) {
  return !name.empty() && name.size() <= kMaxName && scene::IsDisplayText(name);
}

// A property's text, or nothing when it is absent or not a plain string.
struct Property {
  bool present = false;
  const std::string *text = nullptr;
};

Property Find(const kdl::Node &node, std::string_view name) {
  for (const auto &[key, value] : node.properties) {
    if (key == name) {
      const bool plain =
          !value.type && std::holds_alternative<std::string>(value.data);
      return {true, plain ? &std::get<std::string>(value.data) : nullptr};
    }
  }
  return {};
}

}  // namespace

bool IsBundleId(std::string_view id) {
  std::size_t labels = 0;
  while (true) {
    const std::size_t dot = id.find('.');
    if (!IsLabel(id.substr(0, dot))) {
      return false;
    }
    ++labels;
    if (dot == std::string_view::npos) {
      return labels >= 2;
    }
    id.remove_prefix(dot + 1);
  }
}

std::expected<Manifest, std::string> ParseManifest(std::string_view text) {
  if (text.size() > kMaxManifestBytes) {
    return Problem("too large");
  }
  const auto document = kdl::Parse(text);
  if (!document) {
    return Problem(document.error().Message());
  }
  if (document->nodes.size() != 1) {
    return Problem("malformed node");
  }
  const kdl::Node &node = document->nodes.front();
  if (node.name != "app" || node.type || node.has_children ||
      !node.arguments.empty()) {
    return Problem("malformed node");
  }
  for (const auto &[name, value] : node.properties) {
    if (std::ranges::find(kKnown, name) == kKnown.end()) {
      return Problem("unknown property " + name);
    }
  }
  for (const std::string_view required : kRequired) {
    if (!Find(node, required).present) {
      return Problem("missing " + std::string(required));
    }
  }
  const Property id = Find(node, "id");
  const Property name = Find(node, "name");
  const Property entry = Find(node, "entry");
  const Property icon = Find(node, "icon");
  if (id.text == nullptr || !IsBundleId(*id.text)) {
    return Problem("invalid id");
  }
  if (name.text == nullptr || !IsName(*name.text)) {
    return Problem("invalid name");
  }
  if (entry.text == nullptr || !IsFileName(*entry.text)) {
    return Problem("invalid entry");
  }
  if (icon.present && (icon.text == nullptr || !IsFileName(*icon.text))) {
    return Problem("invalid icon");
  }
  return Manifest{*id.text, *name.text, *entry.text,
                  icon.present ? *icon.text : std::string()};
}

}  // namespace solibre::display
