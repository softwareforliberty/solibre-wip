// What the service's system tests share: making and reading files on a scratch
// tree, and looking at its entries.
#ifndef SOLIBRE_TESTS_CONFIG_SERVICE_SYS_FILES_H_
#define SOLIBRE_TESTS_CONFIG_SERVICE_SYS_FILES_H_

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "kit/unique_fd.h"
#include "service/core/layout.h"
#include "service/core/ports.h"
#include "service/sys/tree.h"

namespace solibre::config::testing {

namespace fs = std::filesystem;

// The permission bits of a mode.
inline constexpr unsigned kPermissionBits = 07777;

/// The scope roots of a test's folder: its edition's `root`, and a machine
/// folder beside it.
inline ScopeRoots EditionRoots(const fs::path &root) {
  return ScopeRoots{.edition = root.string(),
                    .machine = (root / "../machine").string()};
}

/// The folder a test's edition root is made in, under the scratch folder.
inline fs::path EditionIn(const std::string &scratch) {
  return fs::path(scratch) / "edition";
}

/// A test's edition folder, made, and the layout whose edition root it is.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct EditionFolders {
  explicit EditionFolders(const std::string &scratch)
      : root(EditionIn(scratch)), layout(EditionRoots(root)) {
    fs::create_directories(root);
  }

  fs::path root;
  Layout layout;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// An app list that reserves no app.
inline bool NoReservedApp(std::string_view /*app*/) { return false; }

/// An app list that reserves the display's folder alone.
inline bool DisplayIsReserved(std::string_view app) {
  return app == "org.solibre.display";
}

/// What the file holds.
inline std::string Slurp(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// Makes the file with `text`, and the folders above it.
inline void Put(const fs::path &path, const std::string &text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

/// What `lstat` finds at `path`.
inline struct stat Stat(const fs::path &path) {
  struct stat info {};
  ::lstat(path.c_str(), &info);
  return info;
}

/// The permission bits of the entry at `path`.
inline unsigned Mode(const fs::path &path) {
  return Stat(path).st_mode & kPermissionBits;
}

/// Whether anything is at `path`, a link included, followed or not.
inline bool Exists(const fs::path &path) {
  return fs::exists(fs::symlink_status(path));
}

/// Gives the entry at `path` exactly this mode.
inline void Chmod(const fs::path &path, mode_t mode) {
  ::fchmodat(AT_FDCWD, path.c_str(), mode, 0);
}

/// Gives the entry at `path` this owner and group, not following a link.
inline void Chown(const fs::path &path, uid_t uid, gid_t gid) {
  ::fchownat(AT_FDCWD, path.c_str(), uid, gid, AT_SYMLINK_NOFOLLOW);
}

/// The folder at `path`, opened, or none.
inline kit::UniqueFd OpenDir(const fs::path &path) {
  auto folder = OpenFolder(AT_FDCWD, path.string());
  return folder.has_value() ? std::move(*folder) : kit::UniqueFd();
}

/// The names in `folder` that start with `prefix`.
inline std::vector<std::string> Starting(const fs::path &folder,
                                         const std::string &prefix) {
  std::vector<std::string> names;
  for (const auto &entry : fs::directory_iterator(folder)) {
    const std::string name = entry.path().filename().string();
    if (name.starts_with(prefix)) {
      names.push_back(name);
    }
  }
  return names;
}

/// How many entries are in `folder`, below it too.
inline std::size_t CountEntries(const fs::path &folder) {
  std::size_t count = 0;
  for (const auto &entry : fs::recursive_directory_iterator(folder)) {
    static_cast<void>(entry);
    ++count;
  }
  return count;
}

/// Whether a result of `Prepare` or `EnsureFile` holds the alternative `T`.
template <typename T>
bool Holds(const std::expected<Prepared, FileFailure> &prepared) {
  return prepared.has_value() && std::holds_alternative<T>(*prepared);
}

/// The stamp a result of `Prepare` or `EnsureFile` holds, or none.
inline std::optional<Stamp> StampIn(
    const std::expected<Prepared, FileFailure> &prepared) {
  if (prepared.has_value()) {
    if (const Stamp *stamp = std::get_if<Stamp>(&*prepared)) {
      return *stamp;
    }
  }
  return std::nullopt;
}

/// Whether a result failed with the errno `error`.
template <typename Value>
bool FailedWith(const std::expected<Value, FileFailure> &result, int error) {
  return !result.has_value() && result.error().error == error;
}

}  // namespace solibre::config::testing

#endif  // SOLIBRE_TESTS_CONFIG_SERVICE_SYS_FILES_H_
