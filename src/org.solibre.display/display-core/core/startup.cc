#include "startup.h"

#include <kdl.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace solibre::display {

namespace {

constexpr std::string_view kInvalid = "invalid startup file";
constexpr std::string_view kNode = "test-client";

// Whether the node is `test-client "<title>"` and nothing else.
bool IsClient(const kdl::Node &node) {
  if (node.type || node.name != kNode || node.has_children ||
      !node.properties.empty() || node.arguments.size() != 1 ||
      node.arguments.front().type) {
    return false;
  }
  const auto *title = std::get_if<std::string>(&node.arguments.front().data);
  return title != nullptr && !title->empty() &&
         title->size() <= kMaxStartupTitle;
}

}  // namespace

std::expected<std::vector<std::string>, std::string> ReadStartupFile(
    std::optional<std::string_view> text) {
  std::vector<std::string> titles;
  if (!text) {
    return titles;
  }
  const auto document = kdl::Parse(*text);
  if (!document) {
    return std::unexpected(document.error().Message());
  }
  if (document->nodes.size() > kMaxStartupClients ||
      !std::ranges::all_of(document->nodes, IsClient)) {
    return std::unexpected(std::string(kInvalid));
  }
  for (const kdl::Node &node : document->nodes) {
    titles.push_back(std::get<std::string>(node.arguments.front().data));
  }
  return titles;
}

std::optional<StartupQueue::Entry> StartupQueue::Next(Millis now) {
  if (started_ >= titles_.size()) {
    return std::nullopt;
  }
  if (started_ > 0 && !shown_ && now < started_at_ + kPatience) {
    return std::nullopt;
  }
  started_at_ = now;
  shown_ = false;
  const std::size_t index = started_++;
  return Entry{index, titles_[index]};
}

std::optional<StartupQueue::Millis> StartupQueue::NextDeadline() const {
  if (started_ == 0 || started_ >= titles_.size() || shown_) {
    return std::nullopt;
  }
  return started_at_ + kPatience;
}

}  // namespace solibre::display
