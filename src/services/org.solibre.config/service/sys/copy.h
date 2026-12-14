// R24's copy of an entry another owner has, into a name `config` owns, and the
// removal of a folder with what it holds. Both walk by descriptor and never
// follow a link.
#ifndef SOLIBRE_CONFIG_SERVICE_SYS_COPY_H_
#define SOLIBRE_CONFIG_SERVICE_SYS_COPY_H_

#include <cstddef>
#include <expected>
#include <string>

namespace solibre::config {

/// The deepest a copied folder goes, the replaced folder counting as the
/// first (R24).
inline constexpr int kCopyDepth = 16;
/// The most folders and files one copy takes (R24).
inline constexpr std::size_t kCopyEntries = 1024;
/// The deepest level at which a removal opens a folder, the removed folder
/// counting as the first (Limits). What lies deeper stays on disk.
inline constexpr int kRemoveDepth = 64;

/// Copies the regular file `name` of `from_dir` into `to_name` of `to_dir`,
/// owned by the caller with mode 0644. `to_name` must not exist. The errno on
/// a failure, with nothing left at `to_name`.
[[nodiscard]] std::expected<void, int> CopyFile(int from_dir,
                                                const std::string &name,
                                                int to_dir,
                                                const std::string &to_name);

/// Copies the folder `name` of `from_dir` into `to_name` of `to_dir`, which
/// must not exist, down through its folders: every folder and regular file
/// the caller can read, owned by the caller with the modes 0755 and 0644.
/// What it can't read, symlinks, other kinds, files over the file limit,
/// folders deeper than `kCopyDepth` and entries past `kCopyEntries` are left
/// out. The errno when `to_name` can't be made, with nothing left there.
[[nodiscard]] std::expected<void, int> CopyFolder(int from_dir,
                                                  const std::string &name,
                                                  int to_dir,
                                                  const std::string &to_name);

/// Removes a file or link, or a folder with what it holds to `kRemoveDepth`
/// levels, without following a link. What can't be removed stays.
void RemoveTree(int dir, const std::string &name);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_SYS_COPY_H_
