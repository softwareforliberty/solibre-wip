// The small files' system calls.
#include "sys/files.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>  // NOLINT(modernize-deprecated-headers): renameat is POSIX
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"

namespace solibre::display {

namespace {

constexpr mode_t kFileMode = 0644;
constexpr std::size_t kChunk = 4096;

/// Reads `fd` to its end, `EFBIG` past `limit` bytes.
std::expected<std::string, int> ReadAll(int fd, std::size_t limit) {
  std::string text;
  std::array<char, kChunk> chunk{};
  while (true) {
    const ssize_t got = ::read(fd, chunk.data(), chunk.size());
    if (got == -1 && errno == EINTR) {
      continue;
    }
    if (got == -1) {
      return std::unexpected(errno);
    }
    if (got == 0) {
      return text;
    }
    text.append(chunk.data(), static_cast<std::size_t>(got));
    if (text.size() > limit) {
      return std::unexpected(EFBIG);
    }
  }
}

/// Writes all of `text` to `fd`.
std::expected<void, int> WriteAll(int fd, std::string_view text) {
  while (!text.empty()) {
    const ssize_t put = ::write(fd, text.data(), text.size());
    if (put == -1 && errno == EINTR) {
      continue;
    }
    if (put == -1) {
      return std::unexpected(errno);
    }
    text.remove_prefix(static_cast<std::size_t>(put));
  }
  return {};
}

}  // namespace

std::expected<std::optional<std::string>, int> ReadSmallFile(
    const std::string &path, std::size_t limit) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd fd(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOCTTY));
  if (!fd.Valid()) {
    if (errno == ENOENT) {
      return std::optional<std::string>();
    }
    return std::unexpected(errno);
  }
  auto text = ReadAll(fd.Get(), limit);
  if (!text.has_value()) {
    return std::unexpected(text.error());
  }
  return std::optional<std::string>(std::move(*text));
}

std::expected<kit::UniqueFd, int> OpenFolder(const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd folder(
      ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOCTTY));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!folder.Valid()) {
    return std::unexpected(errno);
  }
  return folder;
}

namespace {

// The names in a folder, the dot names left out.
std::expected<std::vector<std::string>, int> NamesInFolder(int directory) {
  // `fdopendir` keeps the descriptor it is given, so it is given a copy.
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd copy(::fcntl(directory, F_DUPFD_CLOEXEC, 0));
  if (!copy.Valid()) {
    return std::unexpected(errno);
  }
  DIR *const stream = ::fdopendir(copy.Get());
  if (stream == nullptr) {
    return std::unexpected(errno);
  }
  static_cast<void>(copy.Release());
  std::vector<std::string> names;
  // readdir gives nothing more with errno unchanged at the end of the folder.
  errno = 0;
  while (const dirent *entry = ::readdir(stream)) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
    const std::string_view name(entry->d_name);
    if (name != "." && name != "..") {
      names.emplace_back(name);
    }
  }
  const int read_error = errno;
  ::closedir(stream);
  if (read_error != 0) {
    return std::unexpected(read_error);
  }
  return names;
}

// Removes a file or link of a folder, or a folder that is empty; false with
// errno set when it cannot.
bool RemoveEntry(int directory, const std::string &name) {
  if (::unlinkat(directory, name.c_str(), 0) == 0) {
    return true;
  }
  return errno == EISDIR &&
         ::unlinkat(directory, name.c_str(), AT_REMOVEDIR) == 0;
}

}  // namespace

std::expected<void, int> EmptyFolder(int directory) {
  const auto names = NamesInFolder(directory);
  if (!names.has_value()) {
    return std::unexpected(names.error());
  }
  for (const std::string &name : *names) {
    if (!RemoveEntry(directory, name)) {
      return std::unexpected(errno);
    }
  }
  return {};
}

std::expected<void, int> ReplaceFile(int directory, std::string_view name,
                                     std::string_view text) {
  if (name.find('/') != std::string_view::npos) {
    return std::unexpected(EINVAL);
  }
  const std::string temporary = std::string(name) + ".new";
  {
    // open is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const kit::UniqueFd fd(::openat(
        directory, temporary.c_str(),
        O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, kFileMode));
    if (!fd.Valid()) {
      return std::unexpected(errno);
    }
    if (auto written = WriteAll(fd.Get(), text); !written.has_value()) {
      ::unlinkat(directory, temporary.c_str(), 0);
      return written;
    }
  }
  if (::renameat(directory, temporary.c_str(), directory,
                 std::string(name).c_str()) != 0) {
    const int error = errno;
    ::unlinkat(directory, temporary.c_str(), 0);
    return std::unexpected(error);
  }
  return {};
}

}  // namespace solibre::display
