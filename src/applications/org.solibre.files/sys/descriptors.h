// Descriptors for Files' file system edge (files-app Q1): a descriptor that
// closes itself, and the walk from the root down a path that follows no link.
#ifndef SOLIBRE_FILES_SYS_DESCRIPTORS_H_
#define SOLIBRE_FILES_SYS_DESCRIPTORS_H_

#include <expected>
#include <string>
#include <utility>

namespace solibre::files {

/// A file descriptor, closed when it goes out of scope.
class Fd {
 public:
  Fd() = default;
  explicit Fd(int fd) : fd_(fd) {}
  ~Fd();
  Fd(const Fd &) = delete;
  Fd &operator=(const Fd &) = delete;
  Fd(Fd &&other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
  Fd &operator=(Fd &&other) noexcept;

  [[nodiscard]] int Get() const { return fd_; }

 private:
  int fd_ = -1;
};

/// An entry as its folder and its name in it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the calls read.
struct Located {
  Fd folder;
  std::string name;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Opens the folder `name` of the folder `parent`, never through a link, for
/// reading when `to_read`, else only to go through it and to act on its
/// entries; the errno of what fails.
[[nodiscard]] std::expected<Fd, int> OpenFolderAt(int parent,
                                                  const std::string &name,
                                                  bool to_read);

/// Opens the folder at the absolute `path`, one segment at a time and through
/// no link, for reading when `to_read`; the errno of what fails, `ELOOP` or
/// `ENOTDIR` for a link in the way.
[[nodiscard]] std::expected<Fd, int> OpenFolderPath(const std::string &path,
                                                    bool to_read);

/// The entry at the absolute `path` as the folder that holds it, opened through
/// no link, and its name; `EINVAL` for a path with no name, such as `/`.
[[nodiscard]] std::expected<Located, int> Locate(const std::string &path);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_DESCRIPTORS_H_
