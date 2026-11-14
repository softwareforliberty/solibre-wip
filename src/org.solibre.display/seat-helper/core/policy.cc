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

std::string Join(const std::deque<std::string> &parts) {
  std::string path;
  for (const std::string &part : parts) {
    path += '/';
    path += part;
  }
  return path.empty() ? std::string(1, '/') : path;
}

// Whether `parts` begin with `base`, as they are written.
bool BeginsWith(const std::deque<std::string> &parts,
                const std::deque<std::string> &base) {
  return std::ranges::mismatch(base, parts).in1 == base.end();
}

// Walks a path, one component at a time, with the links replaced as they are
// met. A link's target is put in front of what is left to walk.
class Walk {
 public:
  Walk(std::string_view path, std::string_view folder, const LinkReader &links)
      : pending_(Components(path)),
        folder_(Components(folder)),
        links_(&links) {}

  // The place reached so far, as an absolute path.
  [[nodiscard]] std::string Here() const { return Join(resolved_); }

  // Walks to the end. Gives the errno of the first component that cannot be
  // walked: `ENOENT` for one that is missing, or what the read gave; and
  // `EACCES` when it ends outside the folder.
  std::optional<int> Run();

 private:
  std::optional<int> Step(const std::string &component);
  std::optional<int> Follow(const std::string &target);

  std::deque<std::string> pending_;
  std::deque<std::string> folder_;
  std::deque<std::string> resolved_;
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
  return BeginsWith(resolved_, folder_) ? std::nullopt : std::optional(EACCES);
}

std::optional<int> Walk::Step(const std::string &component) {
  if (component == "." || component == "..") {
    if (component == ".." && !resolved_.empty()) {
      resolved_.pop_back();
    }
    return std::nullopt;
  }
  resolved_.push_back(component);
  // A place that is neither in the folder nor above it is never read, however
  // the path got there, with `..` or a link.
  if (!BeginsWith(resolved_, folder_) && !BeginsWith(folder_, resolved_)) {
    return EACCES;
  }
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
  if (!path.starts_with('/')) {
    return std::unexpected(EACCES);
  }
  Walk walk(path, devices_folder, links);
  if (const std::optional<int> error = walk.Run()) {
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
