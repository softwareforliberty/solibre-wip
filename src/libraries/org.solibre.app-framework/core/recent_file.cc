#include "recent_file.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "kdl.h"
#include "recent_documents.h"

namespace solibre::appframework::detail {

namespace {

constexpr std::string_view kNode = "document";

// The path of a `document` node of one string argument, or none.
std::optional<std::string> PathOf(const kdl::Node &node) {
  if (node.name != kNode || node.arguments.size() != 1 ||
      !node.properties.empty() || node.has_children) {
    return std::nullopt;
  }
  const auto *path = std::get_if<std::string>(&node.arguments.front().data);
  if (path == nullptr || !path->starts_with('/')) {
    return std::nullopt;
  }
  return *path;
}

}  // namespace

std::vector<std::string> ParseRecent(std::string_view text) {
  if (text.size() > kMostRecentFileBytes) {
    return {};
  }
  const auto document = kdl::Parse(text);
  if (!document) {
    return {};
  }
  std::vector<std::string> paths;
  for (const kdl::Node &node : document->nodes) {
    if (paths.size() >= kMostRecent) {
      break;
    }
    if (auto path = PathOf(node)) {
      paths.push_back(std::move(*path));
    }
  }
  return paths;
}

std::optional<std::string> FormatRecent(const std::vector<std::string> &paths) {
  kdl::Document document;
  for (const std::string &path : paths) {
    kdl::Node node;
    node.name = std::string(kNode);
    node.arguments.push_back({.data = path, .type = std::nullopt});
    document.nodes.push_back(std::move(node));
  }
  auto text = kdl::Write(document);
  if (!text) {
    return std::nullopt;
  }
  return std::move(*text);
}

}  // namespace solibre::appframework::detail
