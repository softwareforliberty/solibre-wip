#include "policy.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "shared/devices.h"

namespace solibre::display {

namespace {

// Linux's open flags, the same on x86-64 and aarch64: the two bits of the
// access mode (3 is not a mode) and O_NONBLOCK.
constexpr std::uint32_t kAccessMask = 03;
constexpr std::uint32_t kBothAccessBits = 03;
constexpr std::uint32_t kNonBlock = 04000;

constexpr std::size_t kMaxLinks = 40;

// The components of a path, with the empty ones left out.
std::deque<std::string> Components(std::string_view path) {
  std::deque<std::string> parts;
  while (!path.empty()) {
    const std::size_t slash = path.find('/');
    const std::string_view part = path.substr(0, slash);
    if (!part.empty()) {
      parts.emplace_back(part);
    }
    path.remove_prefix(slash == std::string_view::npos ? path.size()
                                                       : slash + 1);
  }
  return parts;
}

std::string Join(const std::vector<std::string> &parts) {
  std::string path;
  for (const std::string &part : parts) {
    path += '/';
    path += part;
  }
  return path.empty() ? std::string(1, '/') : path;
}

bool IsInside(std::string_view path, std::string_view folder) {
  return path.starts_with(folder) &&
         (path.size() == folder.size() || path[folder.size()] == '/');
}

// Whether the path's components begin with the folder's, as they are written,
// with no link or `..` worked out.
bool BeginsWithFolder(std::string_view path, std::string_view folder) {
  const std::deque<std::string> parts = Components(path);
  const std::deque<std::string> base = Components(folder);
  return parts.size() >= base.size() &&
         std::equal(base.begin(), base.end(), parts.begin());
}

// Walks a path, one component at a time, with the links replaced as they are
// met. A link's target is put in front of what is left to walk.
class Walk {
 public:
  Walk(std::string_view path, const LinkReader &links)
      : pending_(Components(path)), links_(&links) {}

  // The place reached so far, as an absolute path.
  [[nodiscard]] std::string Here() const { return Join(resolved_); }

  // Walks to the end. Gives the errno of the first component that cannot be
  // walked: `ENOENT` for one that is missing, or what the read gave.
  std::optional<int> Run();

 private:
  std::optional<int> Step(const std::string &component);
  std::optional<int> Follow(const std::string &target);

  std::deque<std::string> pending_;
  std::vector<std::string> resolved_;
  const LinkReader *links_;
  std::size_t followed_ = 0;
};

std::optional<int> Walk::Run() {
  while (!pending_.empty()) {
    const std::string component = std::move(pending_.front());
    pending_.pop_front();
    if (const std::optional<int> error = Step(component)) {
      return error;
    }
  }
  return std::nullopt;
}

std::optional<int> Walk::Step(const std::string &component) {
  if (component == ".") {
    return std::nullopt;
  }
  if (component == "..") {
    if (!resolved_.empty()) {
      resolved_.pop_back();
    }
    return std::nullopt;
  }
  resolved_.push_back(component);
  const auto link = links_->ReadLink(Join(resolved_));
  if (!link) {
    resolved_.pop_back();
    return link.error() == ENOTDIR ? ENOENT : link.error();
  }
  const std::optional<std::string> &target = *link;
  if (!target) {
    return std::nullopt;
  }
  resolved_.pop_back();
  return Follow(*target);
}

std::optional<int> Walk::Follow(const std::string &target) {
  if (++followed_ > kMaxLinks) {
    return ELOOP;
  }
  if (target.starts_with('/')) {
    resolved_.clear();
  }
  std::deque<std::string> parts = Components(target);
  pending_.insert(pending_.begin(), std::make_move_iterator(parts.begin()),
                  std::make_move_iterator(parts.end()));
  return std::nullopt;
}

}  // namespace

std::optional<int> CheckFlags(std::uint32_t flags) {
  const bool only_allowed = (flags & ~(kAccessMask | kNonBlock)) == 0;
  const bool access_mode = (flags & kAccessMask) != kBothAccessBits;
  return only_allowed && access_mode ? std::nullopt : std::optional(EINVAL);
}

std::expected<std::string, int> ResolveDevicePath(
    std::string_view path, std::string_view devices_folder,
    const LinkReader &links) {
  if (!path.starts_with('/') || !BeginsWithFolder(path, devices_folder)) {
    return std::unexpected(EACCES);
  }
  Walk walk(path, links);
  const std::optional<int> error = walk.Run();
  if (!IsInside(walk.Here(), devices_folder)) {
    return std::unexpected(EACCES);
  }
  if (error) {
    return std::unexpected(*error == ELOOP ? EACCES : *error);
  }
  return walk.Here();
}

std::optional<DeviceKind> IsAllowedDevice(const DeviceFacts &facts) {
  if (!facts.character_device || !facts.link) {
    return std::nullopt;
  }
  if (IsScreenDevice(facts.link->subsystem, facts.link->sysname)) {
    return DeviceKind::kScreen;
  }
  if (IsEventDevice(facts.link->subsystem, facts.link->sysname)) {
    return DeviceKind::kInput;
  }
  return std::nullopt;
}

}  // namespace solibre::display
