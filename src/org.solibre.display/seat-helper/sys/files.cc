#include "sys/files.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <expected>
#include <string>
#include <string_view>

#include "shared/unique_fd.h"

namespace solibre::display {

std::expected<UniqueFd, int> OpenFolder(std::string_view path) {
  const std::string file(path);
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  UniqueFd fd(
      ::open(file.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return fd;
}

std::expected<UniqueFd, int> OpenProgram(std::string_view path) {
  const std::string file(path);
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  UniqueFd fd(::open(file.c_str(), O_PATH | O_CLOEXEC));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return fd;
}

std::expected<void, int> RemoveFile(std::string_view path) {
  const std::string file(path);
  if (::unlink(file.c_str()) != 0 && errno != ENOENT) {
    return std::unexpected(errno);
  }
  return {};
}

std::string ErrorText(int error) {
  // The helper has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  return std::strerror(error);
}

void PrintLine(std::string_view line) {
  std::string text(line);
  text += '\n';
  // A line that cannot be written has nowhere else to go.
  static_cast<void>(::write(STDERR_FILENO, text.data(), text.size()));
}

}  // namespace solibre::display
