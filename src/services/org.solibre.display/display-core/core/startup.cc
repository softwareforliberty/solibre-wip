#include "startup.h"

#include <kdl.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace solibre::display {

namespace {

constexpr std::string_view kInvalid = "invalid startup file";
constexpr std::string_view kDesktopNode = "desktop";
constexpr std::string_view kClientNode = "test-client";
constexpr std::string_view kAppNode = "app";

// The node's one argument, a string, when the node has nothing else.
const std::string *OnlyArgument(const kdl::Node &node) {
  if (node.type || node.has_children || !node.properties.empty() ||
      node.arguments.size() != 1 || node.arguments.front().type) {
    return nullptr;
  }
  return std::get_if<std::string>(&node.arguments.front().data);
}

bool Bare(const kdl::Node &node) {
  return !node.type && !node.has_children && node.properties.empty() &&
         node.arguments.empty();
}

// What the node asks for, when it is `desktop`, `test-client "<title>"` or
// `app "<id>"` and nothing else.
std::optional<StartupEntry> EntryOf(const kdl::Node &node) {
  if (node.name == kDesktopNode && Bare(node)) {
    return StartupEntry{.kind = StartupEntry::Kind::kDesktop, .text = {}};
  }
  const std::string *argument = OnlyArgument(node);
  if (argument == nullptr || argument->empty()) {
    return std::nullopt;
  }
  if (node.name == kClientNode && argument->size() <= kMaxStartupTitle) {
    return StartupEntry{.kind = StartupEntry::Kind::kTestClient,
                        .text = *argument};
  }
  if (node.name == kAppNode) {
    return StartupEntry{.kind = StartupEntry::Kind::kApp, .text = *argument};
  }
  return std::nullopt;
}

// Whether the entry repeats one that is allowed once.
bool Repeats(const StartupEntry &entry,
             const std::vector<StartupEntry> &entries) {
  return entry.kind != StartupEntry::Kind::kTestClient &&
         std::ranges::any_of(entries, [&entry](const StartupEntry &seen) {
           return seen.kind == entry.kind && seen.text == entry.text;
         });
}

}  // namespace

std::expected<std::vector<StartupEntry>, std::string> ReadStartupFile(
    std::optional<std::string_view> text) {
  std::vector<StartupEntry> entries;
  if (!text) {
    return entries;
  }
  const auto document = kdl::Parse(*text);
  if (!document) {
    return std::unexpected(document.error().Message());
  }
  if (document->nodes.size() > kMaxStartupClients) {
    return std::unexpected(std::string(kInvalid));
  }
  for (const kdl::Node &node : document->nodes) {
    auto entry = EntryOf(node);
    if (!entry || Repeats(*entry, entries)) {
      return std::unexpected(std::string(kInvalid));
    }
    entries.push_back(*std::move(entry));
  }
  return entries;
}

std::optional<StartupQueue::Due> StartupQueue::Next(Millis now) {
  if (started_ >= entries_.size()) {
    return std::nullopt;
  }
  if (started_ > 0 && !shown_ && now < started_at_ + kPatience) {
    return std::nullopt;
  }
  started_at_ = now;
  shown_ = false;
  const std::size_t index = started_++;
  return Due{.index = index, .entry = entries_[index]};
}

std::optional<StartupQueue::Millis> StartupQueue::NextDeadline() const {
  if (started_ == 0 || started_ >= entries_.size() || shown_) {
    return std::nullopt;
  }
  return started_at_ + kPatience;
}

}  // namespace solibre::display
