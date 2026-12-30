#include "manifest.h"

#include <kdl.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "document_format.h"
#include "scene/menus.h"

namespace solibre::display {

namespace {

constexpr std::size_t kMaxName = 64;
constexpr std::size_t kMaxFile = 255;
constexpr std::array<std::string_view, 3> kRequired{"id", "name", "entry"};
constexpr std::array<std::string_view, 16> kKnown{
    "id",      "name",   "entry",     "icon",    "opens",     "rights",
    "version", "build",  "developer", "summary", "copyright", "website",
    "support", "issues", "license",   "credits"};
constexpr std::size_t kMaxUrl = 255;
constexpr std::string_view kHttps = "https://";

std::unexpected<std::string> Problem(std::string_view text) {
  return std::unexpected(std::string(text));
}

// Whether a character may follow the previous one in a label: a lower case
// letter or a digit, or a hyphen that is not doubled.
bool IsLabelChar(char each, char previous) {
  const bool word =
      (each >= 'a' && each <= 'z') || (each >= '0' && each <= '9');
  return word || (each == '-' && previous != '-');
}

bool IsLabel(std::string_view label) {
  if (label.empty() || label.front() == '-' || label.back() == '-') {
    return false;
  }
  char previous = '\0';
  for (const char each : label) {
    if (!IsLabelChar(each, previous)) {
      return false;
    }
    previous = each;
  }
  return true;
}

bool IsFileName(std::string_view name) {
  return !name.empty() && name.size() <= kMaxFile && name != "." &&
         name != ".." && !name.contains('/');
}

// The formats an `opens` lists: one or more of `text` and `csv` separated by
// single spaces, none twice (spreadsheet R31), or none when it isn't such a
// list.
std::optional<DocumentFormats> OpensOf(std::string_view value) {
  DocumentFormats formats;
  while (true) {
    const std::size_t space = value.find(' ');
    const std::string_view word = value.substr(0, space);
    if (word != "text" && word != "csv") {
      return std::nullopt;
    }
    const DocumentFormat format =
        word == "text" ? DocumentFormat::kText : DocumentFormat::kCsv;
    if (!formats.Add(format)) {
      return std::nullopt;
    }
    if (space == std::string_view::npos) {
      return formats;
    }
    value.remove_prefix(space + 1);
  }
}

bool IsOpens(std::string_view value) { return OpensOf(value).has_value(); }

bool IsTheme(std::string_view value) { return value == "theme"; }

bool IsName(std::string_view name) {
  return !name.empty() && name.size() <= kMaxName && scene::IsDisplayText(name);
}

// An About value: 1 to `most` bytes of display text.
bool IsAbout(std::string_view value, std::size_t most) {
  return !value.empty() && value.size() <= most && scene::IsDisplayText(value);
}

// A web address: `https://` and at least one more byte, at most 255 in all.
bool IsUrl(std::string_view value) {
  return value.size() > kHttps.size() && value.size() <= kMaxUrl &&
         value.starts_with(kHttps) && scene::IsDisplayText(value);
}

// An About value and the member that holds it.
struct AboutRule {
  std::string_view key;
  std::string AboutKeys::*member;
  std::size_t most;
};

constexpr std::array<AboutRule, 10> kAboutRules{{
    {.key = "version", .member = &AboutKeys::version, .most = 32},
    {.key = "build", .member = &AboutKeys::build, .most = 32},
    {.key = "developer", .member = &AboutKeys::developer, .most = 64},
    {.key = "summary", .member = &AboutKeys::summary, .most = 255},
    {.key = "copyright", .member = &AboutKeys::copyright, .most = 128},
    {.key = "website", .member = &AboutKeys::website, .most = 0},
    {.key = "support", .member = &AboutKeys::support, .most = 0},
    {.key = "issues", .member = &AboutKeys::issues, .most = 0},
    {.key = "license", .member = &AboutKeys::license, .most = 64},
    {.key = "credits", .member = &AboutKeys::credits, .most = 512},
}};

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
      return {.present = true,
              .text = plain ? &std::get<std::string>(value.data) : nullptr};
    }
  }
  return {};
}

// What is wrong with the shape of the manifest's node: its name, its
// arguments and children, and its properties' names.
std::optional<std::string> ShapeProblem(const kdl::Node &node) {
  if (node.name != "app" || node.type || node.has_children ||
      !node.arguments.empty()) {
    return "malformed node";
  }
  for (const auto &[name, value] : node.properties) {
    if (std::ranges::find(kKnown, name) == kKnown.end()) {
      return "unknown property " + name;
    }
  }
  for (const std::string_view required : kRequired) {
    if (!Find(node, required).present) {
      return "missing " + std::string(required);
    }
  }
  return std::nullopt;
}

// Whether the property is a plain string that the check passes.
bool Valid(const Property &property, bool (*check)(std::string_view)) {
  return property.text != nullptr && check(*property.text);
}

// Whether the property is absent, or valid.
bool Optional(const Property &property, bool (*check)(std::string_view)) {
  return !property.present || Valid(property, check);
}

// The About values of the node, or `invalid <key>` for the first that breaks
// its rule.
std::expected<AboutKeys, std::string> AboutOf(const kdl::Node &node) {
  AboutKeys about;
  for (const AboutRule &rule : kAboutRules) {
    const Property property = Find(node, rule.key);
    if (!property.present) {
      continue;
    }
    const bool url = rule.most == 0;
    const bool valid =
        property.text != nullptr &&
        (url ? IsUrl(*property.text) : IsAbout(*property.text, rule.most));
    if (!valid) {
      return Problem("invalid " + std::string(rule.key));
    }
    about.*rule.member = *property.text;
  }
  return about;
}

// The manifest the node's properties make, or what is wrong with one.
std::expected<Manifest, std::string> ManifestOf(const kdl::Node &node) {
  const Property id = Find(node, "id");
  const Property name = Find(node, "name");
  const Property entry = Find(node, "entry");
  const Property icon = Find(node, "icon");
  const Property opens = Find(node, "opens");
  const Property rights = Find(node, "rights");
  if (!Valid(id, IsBundleId)) {
    return Problem("invalid id");
  }
  if (!Valid(name, IsName)) {
    return Problem("invalid name");
  }
  if (!Valid(entry, IsFileName)) {
    return Problem("invalid entry");
  }
  if (!Optional(icon, IsFileName)) {
    return Problem("invalid icon");
  }
  if (!Optional(opens, IsOpens)) {
    return Problem("invalid opens");
  }
  const DocumentFormats formats =
      opens.present ? OpensOf(*opens.text).value_or(DocumentFormats{})
                    : DocumentFormats{};
  if (!Optional(rights, IsTheme)) {
    return Problem("invalid rights");
  }
  auto about = AboutOf(node);
  if (!about) {
    return std::unexpected(std::move(about.error()));
  }
  return Manifest{.id = *id.text,
                  .name = *name.text,
                  .entry = *entry.text,
                  .icon = icon.present ? *icon.text : std::string(),
                  .opens = formats,
                  .theme_right = rights.present,
                  .about = std::move(*about)};
}

}  // namespace

bool IsBundleId(std::string_view id) {
  std::size_t labels = 0;
  for (const auto label : std::views::split(id, '.')) {
    if (!IsLabel(std::string_view(label.begin(), label.end()))) {
      return false;
    }
    ++labels;
  }
  return labels >= 2;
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
  if (const auto shape = ShapeProblem(node)) {
    return Problem(*shape);
  }
  return ManifestOf(node);
}

}  // namespace solibre::display
