// The sysfs tree, read through one root descriptor (R18, R25, R26).
#ifndef SOLIBRE_UDEV_SYS_SYSFS_H_
#define SOLIBRE_UDEV_SYS_SYSFS_H_

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/ports.h"
#include "kit/unique_fd.h"

namespace solibre::udev {

/// A folder's entry.
struct DirEntry {
  std::string name;
  bool is_directory;
};

/// The sysfs root, opened once. Every path it takes is relative to the root,
/// has no `..`, and is walked one component at a time without following a
/// link, so no path leads outside the root and none opens by its full name
/// (R26). Each call that can fail gives an errno.
class Sysfs : public LinkReader {
 public:
  Sysfs(Sysfs &&other) noexcept
      : root_fd_(std::move(other.root_fd_)), root_(std::move(other.root_)) {}
  Sysfs(const Sysfs &) = delete;
  Sysfs &operator=(const Sysfs &) = delete;
  Sysfs &operator=(Sysfs &&) = delete;
  ~Sysfs() override = default;

  /// Opens `root`, which must be a folder.
  [[nodiscard]] static std::expected<Sysfs, int> Open(std::string_view root);

  /// The root's path, for building syspaths.
  [[nodiscard]] const std::string &Root() const { return root_; }

  /// Reads the file at `relative`, up to 64 KiB of it. A folder gives
  /// `EISDIR`, any other file that is not a regular one `EINVAL`, a link
  /// `ELOOP`, and a file the caller may not read `EACCES` (R25).
  [[nodiscard]] std::expected<std::string, int> ReadAttribute(
      std::string_view relative) const;

  /// Reads the link at `relative`: its target, or `nullopt` for an entry that
  /// is not a link.
  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view relative) const override;

  /// Lists the folder at `relative`, the root for an empty path, in no
  /// particular order and without `.` and `..`.
  [[nodiscard]] std::expected<std::vector<DirEntry>, int> ListDirectory(
      std::string_view relative) const;

  /// Whether `relative` names an entry, a link included.
  [[nodiscard]] bool Exists(std::string_view relative) const;

 private:
  Sysfs(kit::UniqueFd root_fd, std::string root)
      : root_fd_(std::move(root_fd)), root_(std::move(root)) {}

  kit::UniqueFd root_fd_;
  std::string root_;
};

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_SYS_SYSFS_H_
