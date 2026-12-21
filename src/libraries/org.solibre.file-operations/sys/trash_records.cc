#include <solibre/file-operations/system.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "kit/unique_fd.h"

#include "descriptors.h"
#include "kdl.h"

namespace solibre::fileoperations {

namespace {

constexpr std::string_view kExtension = ".kdl";
constexpr std::string_view kNode = "trashed";
constexpr mode_t kRecordMode = 0600;

// The file name of the record of `name`, empty for a name no record has.
std::string FileName(const std::string &name) {
  if (name.empty() || name.contains('/')) {
    return "";
  }
  return name + std::string(kExtension);
}

// `utc` seconds since the epoch as RFC 3339 in UTC.
std::string Rfc3339(std::int64_t utc) {
  constexpr std::size_t kLength = 32;
  const auto seconds = static_cast<std::time_t>(utc);
  std::tm broken{};
  ::gmtime_r(&seconds, &broken);
  std::array<char, kLength> text{};
  const std::size_t length =
      std::strftime(text.data(), text.size(), "%Y-%m-%dT%H:%M:%SZ", &broken);
  return {text.data(), length};
}

// The `origin` of a document of one `trashed` node.
std::optional<std::string> OriginOf(const kdl::Document &document) {
  if (document.nodes.size() != 1 || document.nodes.front().name != kNode) {
    return std::nullopt;
  }
  for (const auto &[name, value] : document.nodes.front().properties) {
    if (name == "origin") {
      if (const auto *text = std::get_if<std::string>(&value.data)) {
        return *text;
      }
    }
  }
  return std::nullopt;
}

// At most `kMostRecordBytes` and one byte more of the file open as `fd`, which
// is more than a record may have.
std::string ReadSome(int fd) {
  std::string text(kMostRecordBytes + 1, '\0');
  std::size_t size = 0;
  while (size < text.size()) {
    const std::span<char> room = std::span<char>(text).subspan(size);
    const ssize_t read = ::read(fd, room.data(), room.size());
    if (read < 0 && errno == EINTR) {
      continue;
    }
    if (read <= 0) {
      break;
    }
    size += static_cast<std::size_t>(read);
  }
  text.resize(size);
  return text;
}

// Writes all of `text` to `fd`.
std::expected<void, int> WriteAll(int fd, const std::string &text) {
  std::size_t done = 0;
  while (done < text.size()) {
    const std::string_view rest = std::string_view(text).substr(done);
    const ssize_t written = ::write(fd, rest.data(), rest.size());
    if (written < 0 && errno == EINTR) {
      continue;
    }
    if (written < 0) {
      return std::unexpected(errno);
    }
    done += static_cast<std::size_t>(written);
  }
  return {};
}

}  // namespace

std::optional<std::string> SysTrashRecords::Origin(const std::string &name) {
  const std::string file = FileName(name);
  const auto records = OpenFolderPath(folder_, false);
  if (file.empty() || !records) {
    return std::nullopt;
  }
  // O_NONBLOCK: a FIFO in a record's place is refused, not waited on.
  // openat is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd opened(
      ::openat(records->Get(), file.c_str(),
               O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  struct stat info {};
  if (opened.Get() < 0 || ::fstat(opened.Get(), &info) != 0 ||
      !S_ISREG(info.st_mode)) {
    return std::nullopt;
  }
  const std::string text = ReadSome(opened.Get());
  if (text.size() > kMostRecordBytes) {
    return std::nullopt;
  }
  const auto document = kdl::Parse(text);
  if (!document) {
    return std::nullopt;
  }
  return OriginOf(*document);
}

std::expected<void, int> SysTrashRecords::Write(const std::string &name,
                                                const std::string &origin,
                                                std::int64_t utc) {
  const std::string file = FileName(name);
  const auto records = OpenFolderPath(folder_, false);
  if (file.empty()) {
    return std::unexpected(EINVAL);
  }
  if (!records) {
    return std::unexpected(records.error());
  }
  kdl::Node node;
  node.name = std::string(kNode);
  node.properties.emplace_back(
      "origin", kdl::Value{.data = origin, .type = std::nullopt});
  node.properties.emplace_back(
      "date", kdl::Value{.data = Rfc3339(utc), .type = std::nullopt});
  const auto text = kdl::Write(kdl::Document{.nodes = {std::move(node)}});
  if (!text) {
    return std::unexpected(EILSEQ);
  }
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd created(::openat(
      records->Get(), file.c_str(),
      O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, kRecordMode));
  if (created.Get() < 0) {
    return std::unexpected(errno);
  }
  const auto written = WriteAll(created.Get(), *text);
  if (!written) {
    // A record written in part is no record.
    ::unlinkat(records->Get(), file.c_str(), 0);
  }
  return written;
}

std::expected<void, int> SysTrashRecords::Remove(const std::string &name) {
  // jscpd:ignore-start (a record is opened the same way to write and to remove
  // it)
  const std::string file = FileName(name);
  const auto records = OpenFolderPath(folder_, false);
  if (file.empty()) {
    return std::unexpected(EINVAL);
  }
  if (!records) {
    return std::unexpected(records.error());
  }
  // jscpd:ignore-end
  if (::unlinkat(records->Get(), file.c_str(), 0) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

bool SysTrashRecords::Exists(const std::string &name) {
  const std::string file = FileName(name);
  const auto records = OpenFolderPath(folder_, false);
  struct stat info {};
  return !file.empty() && records &&
         ::fstatat(records->Get(), file.c_str(), &info, AT_SYMLINK_NOFOLLOW) ==
             0;
}

}  // namespace solibre::fileoperations
