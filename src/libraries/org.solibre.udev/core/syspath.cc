// Resolves a syspath against the sysfs root, link by link.
#include "syspath.h"

#include <cerrno>
#include <cstddef>
#include <expected>
#include <initializer_list>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ports.h"

namespace solibre::udev {
namespace {

// Links followed before a path counts as a loop; the kernel's own limit.
constexpr int kMaxLinks = 40;

// The one absolute literal: the alias callers use for the sysfs root (R18).
constexpr std::string_view kSysAlias = "/sys";

// Gives what follows `prefix` in `path` when `prefix` is a whole run of its
// components, or `nullopt`.
std::optional<std::string_view> StripPrefix(std::string_view path,
                                            std::string_view prefix) {
  if (!path.starts_with(prefix)) {
    return std::nullopt;
  }
  path.remove_prefix(prefix.size());
  if (!path.empty() && path.front() != '/') {
    return std::nullopt;
  }
  return path;
}

// Gives the part of an absolute path under the root or its alias.
std::optional<std::string_view> UnderRoot(std::string_view path,
                                          std::string_view root) {
  if (const auto rest = StripPrefix(path, root)) {
    return rest;
  }
  return StripPrefix(path, kSysAlias);
}

// The components still to resolve, the next one last.
class Pending {
 public:
  void Push(std::string_view path) {
    for (const std::string_view part : std::views::reverse(SplitPath(path))) {
      components_.emplace_back(part);
    }
  }

  [[nodiscard]] bool Empty() const { return components_.empty(); }

  std::string Pop() {
    std::string component = std::move(components_.back());
    components_.pop_back();
    return component;
  }

 private:
  std::vector<std::string> components_;
};

// The path resolved so far, below the root.
class Resolved {
 public:
  [[nodiscard]] const std::string &Path() const { return path_; }
  [[nodiscard]] bool Empty() const { return path_.empty(); }
  void Clear() { path_.clear(); }
  void Append(std::string_view component) {
    path_ = JoinPath({path_, component});
  }
  void DropLast() {
    const std::size_t slash = path_.rfind('/');
    path_.resize(slash == std::string::npos ? 0 : slash);
  }

 private:
  std::string path_;
};

// Walks a path component by component, following the links it meets.
class Walk {
 public:
  Walk(std::string_view root, const LinkReader &links)
      : root_(root), links_(&links) {}

  // Resolves `rest`, a path below the root. Gives false when it leaves the
  // root, follows too many links or meets a link it cannot read.
  bool Run(std::string_view rest) {
    pending_.Push(rest);
    while (!pending_.Empty()) {
      if (!Visit(pending_.Pop())) {
        return false;
      }
    }
    return true;
  }

  [[nodiscard]] const std::string &Path() const { return resolved_.Path(); }

 private:
  bool Visit(const std::string &component) {
    if (component == ".") {
      return true;
    }
    if (component == "..") {
      if (resolved_.Empty()) {
        return false;
      }
      resolved_.DropLast();
      return true;
    }
    return Enter(component);
  }

  // Adds the component, and follows it if it is a link. An entry that is
  // missing is left for the caller.
  bool Enter(const std::string &component) {
    resolved_.Append(component);
    const auto link = links_->ReadLink(resolved_.Path());
    if (!link) {
      return link.error() == ENOENT || link.error() == ENOTDIR;
    }
    const std::optional<std::string> &target = *link;
    if (!target) {
      return true;
    }
    return ++followed_ <= kMaxLinks && Follow(*target);
  }

  // Replaces the link just added by its target, which goes on the pending
  // stack.
  bool Follow(const std::string &target) {
    resolved_.DropLast();
    if (!target.starts_with('/')) {
      pending_.Push(target);
      return true;
    }
    const std::optional<std::string_view> below = UnderRoot(target, root_);
    if (!below) {
      return false;
    }
    resolved_.Clear();
    pending_.Push(*below);
    return true;
  }

  std::string_view root_;
  const LinkReader *links_;
  Pending pending_;
  Resolved resolved_;
  int followed_ = 0;
};

}  // namespace

std::vector<std::string_view> SplitPath(std::string_view path) {
  std::vector<std::string_view> parts;
  std::size_t start = 0;
  while (start < path.size()) {
    std::size_t end = path.find('/', start);
    if (end == std::string_view::npos) {
      end = path.size();
    }
    if (end > start) {
      parts.push_back(path.substr(start, end - start));
    }
    start = end + 1;
  }
  return parts;
}

std::string JoinPath(std::initializer_list<std::string_view> parts) {
  std::string joined;
  for (const std::string_view part : parts) {
    if (part.empty()) {
      continue;
    }
    if (!joined.empty()) {
      joined += '/';
    }
    joined += part;
  }
  return joined;
}

std::string_view LastComponent(std::string_view path) {
  const std::vector<std::string_view> parts = SplitPath(path);
  return parts.empty() ? std::string_view() : parts.back();
}

std::expected<std::string, int> ResolveSyspath(std::string_view path,
                                               std::string_view root,
                                               const LinkReader &links) {
  const std::optional<std::string_view> rest = UnderRoot(path, root);
  Walk walk(root, links);
  if (!rest || !walk.Run(*rest)) {
    return std::unexpected(EINVAL);
  }
  return walk.Path();
}

}  // namespace solibre::udev
