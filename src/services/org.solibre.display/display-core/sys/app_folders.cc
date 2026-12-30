#include "sys/app_folders.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include "core/found_apps.h"
#include "core/manifest.h"
#include "kit/unique_fd.h"

namespace solibre::display {

namespace {

constexpr std::size_t kChunk = 512;

// The reason of an errno, in the words `strerror` gives.
std::string Reason(int error) {
  // The core has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  return std::strerror(error);
}

// What is read of an open manifest: up to one byte more than a manifest may
// hold, so that a longer one reads as `too large`.
std::expected<std::string, std::string> ReadUpToTheLimit(int file) {
  std::string text;
  std::array<char, kChunk> chunk{};
  while (text.size() <= kMaxManifestBytes) {
    const ssize_t got = ::read(file, chunk.data(), chunk.size());
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0) {
      return std::unexpected(Reason(errno));
    }
    if (got == 0) {
      break;
    }
    text.append(chunk.data(), static_cast<std::size_t>(got));
  }
  text.resize(std::min(text.size(), kMaxManifestBytes + 1));
  return text;
}

// The manifest of the bundle folder `name` of `root`: opened with no link
// followed and no wait, and refused unless it is a regular file.
std::expected<std::string, std::string> ReadManifest(int root,
                                                     const std::string &name) {
  // openat is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd folder(::openat(
      root, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
  if (!folder.Valid()) {
    return std::unexpected(Reason(errno));
  }
  const kit::UniqueFd file(
      ::openat(folder.Get(), "manifest.kdl",
               O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!file.Valid()) {
    return std::unexpected(Reason(errno));
  }
  struct stat info {};
  if (::fstat(file.Get(), &info) != 0) {
    return std::unexpected(Reason(errno));
  }
  if (!S_ISREG(info.st_mode)) {
    return std::unexpected("not a regular file");
  }
  return ReadUpToTheLimit(file.Get());
}

}  // namespace

std::vector<BundleEntry> ListBundles(const std::string &path, BundleRoot root) {
  std::vector<BundleEntry> entries;
  // open is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd folder(
      ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (!folder.Valid()) {
    return entries;
  }
  DIR *const stream = ::fdopendir(folder.Get());
  if (stream == nullptr) {
    return entries;
  }
  // The stream owns the folder's descriptor now, as its dirfd.
  const int base = folder.Release();
  while (const dirent *entry = ::readdir(stream)) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
    const std::string name(entry->d_name);
    if (!name.ends_with(".app")) {
      continue;
    }
    struct stat info {};
    const bool is_folder =
        ::fstatat(base, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) == 0 &&
        S_ISDIR(info.st_mode);
    BundleEntry bundle{
        .root = root, .name = name, .folder = is_folder, .manifest = {}};
    if (is_folder && name.size() <= kMaxBundleName) {
      bundle.manifest = ReadManifest(base, name);
    }
    entries.push_back(std::move(bundle));
  }
  ::closedir(stream);
  return entries;
}

}  // namespace solibre::display
