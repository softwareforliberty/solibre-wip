#include "descriptors.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "core/path_text.h"

namespace solibre::files {

namespace {

constexpr int kFolderFlags = O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

// The segments of an absolute path, which is given with no empty one.
class Segments {
 public:
  explicit Segments(std::string_view path) : rest_(path) {}

  [[nodiscard]] bool Done() const { return rest_.empty(); }

  std::string_view Next() {
    const std::size_t slash = rest_.find('/');
    const std::string_view segment = rest_.substr(0, slash);
    rest_ = slash == std::string_view::npos ? std::string_view()
                                            : rest_.substr(slash + 1);
    return segment;
  }

 private:
  std::string_view rest_;
};

}  // namespace

Fd::~Fd() {
  if (fd_ >= 0) {
    ::close(fd_);
  }
}

Fd &Fd::operator=(Fd &&other) noexcept {
  if (this != &other) {
    if (fd_ >= 0) {
      ::close(fd_);
    }
    fd_ = std::exchange(other.fd_, -1);
  }
  return *this;
}

std::expected<Fd, int> OpenFolderAt(int parent, const std::string &name,
                                    bool to_read) {
  // O_PATH goes through a folder with no permission to read it.
  const int flags = kFolderFlags | (to_read ? O_RDONLY : O_PATH);
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Fd folder(::openat(parent, name.c_str(), flags));
  if (folder.Get() < 0) {
    return std::unexpected(errno);
  }
  return folder;
}

std::expected<Fd, int> OpenFolderPath(const std::string &path, bool to_read) {
  if (!path.starts_with('/')) {
    return std::unexpected(EINVAL);
  }
  // The root is the first character of the path, not a path of its own.
  const std::string root = path.substr(0, 1);
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  Fd folder(::open(root.c_str(), O_PATH | kFolderFlags));
  if (folder.Get() < 0) {
    return std::unexpected(errno);
  }
  Segments segments(std::string_view(path).substr(1));
  while (!segments.Done()) {
    const std::string segment(segments.Next());
    // Only the last folder is opened for reading, and only when asked.
    auto next = OpenFolderAt(folder.Get(), segment, to_read && segments.Done());
    if (!next) {
      return next;
    }
    folder = std::move(*next);
  }
  return folder;
}

std::expected<Located, int> Locate(const std::string &path) {
  const std::string name = BaseName(path);
  if (name.empty() || !path.starts_with('/')) {
    return std::unexpected(EINVAL);
  }
  auto folder = OpenFolderPath(Parent(path), false);
  if (!folder) {
    return std::unexpected(folder.error());
  }
  return Located{.folder = std::move(*folder), .name = name};
}

}  // namespace solibre::files
