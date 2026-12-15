#include "system_document_files.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <string>
#include <string_view>

#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/types.h>

#include "kit/unique_fd.h"
#include "system_file_calls.h"

namespace solibre::toolkit::detail {

namespace {

// The characters a temporary file's name takes after the target's name.
constexpr std::string_view kNameCharacters =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr std::size_t kNameSuffix = 6;
// How often a name that is taken is drawn again.
constexpr int kNameTries = 16;
constexpr mode_t kNewMode = 0600;
// The permission bits: a replaced file's set-ID and sticky bits are not kept.
constexpr mode_t kModeBits = 0777;

// `path` cut at its last '/': the folder (`.` when it has none) and the name.
struct Target {
  std::string folder;
  std::string name;
};

Target Split(const std::string &path) {
  const std::size_t slash = path.rfind('/');
  if (slash == std::string::npos) {
    return {".", path};
  }
  // The root folder is the path's own first character.
  return {path.substr(0, slash == 0 ? 1 : slash), path.substr(slash + 1)};
}

// The folder at `path`, opened for reading.
int OpenFolder(const std::string &path) {
  constexpr int kFlags = O_RDONLY | O_DIRECTORY | O_CLOEXEC;
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::open(path.c_str(), kFlags);
}

// `.<name>.` and six characters from the system's random source, or empty
// when it gives none.
std::string TemporaryName(const std::string &name, const FileCalls &calls) {
  std::array<unsigned char, kNameSuffix> entropy{};
  if (calls.getrandom(entropy.data(), entropy.size(), 0) !=
      static_cast<ssize_t>(entropy.size())) {
    return {};
  }
  std::string temporary = "." + name + ".";
  for (const unsigned char byte : entropy) {
    temporary += kNameCharacters[byte % kNameCharacters.size()];
  }
  return temporary;
}

// The mode a saved file takes: the one it replaces when that is a file of
// its own, else the owner's alone.
mode_t ModeFor(int folder, const std::string &name, bool replace) {
  struct stat info {};
  if (replace &&
      ::fstatat(folder, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) == 0 &&
      S_ISREG(info.st_mode)) {
    return info.st_mode & kModeBits;
  }
  return kNewMode;
}

// Writes every chunk to `file`, the first failure's errno kept and the chunks
// after it dropped.
int WriteChunks(int file, const TextChunks &chunks, const FileCalls &calls) {
  int error = 0;
  chunks([file, &error, &calls](std::string_view chunk) {
    while (error == 0 && !chunk.empty()) {
      const ssize_t put = calls.write(file, chunk.data(), chunk.size());
      if (put < 0 && errno == EINTR) {
        continue;
      }
      if (put < 0) {
        error = errno;
        return;
      }
      if (put == 0) {
        // A write that takes nothing of a non-empty chunk would never end.
        error = EIO;
        return;
      }
      chunk.remove_prefix(static_cast<std::size_t>(put));
    }
  });
  return error;
}

// Makes the file `temporary` of the folder, whose content is written, the
// file `name`: replacing any, or, for a new file, failing when one is there.
int Commit(int folder, const std::string &temporary, const std::string &name,
           bool replace) {
  if (replace) {
    // POSIX declares renameat in <stdio.h>, which <cstdio> brings.
    // NOLINTBEGIN(misc-include-cleaner)
    const int renamed =
        ::renameat(folder, temporary.c_str(), folder, name.c_str());
    // NOLINTEND(misc-include-cleaner)
    return renamed == 0 ? 0 : errno;
  }
  // A link fails when the name is taken, which a rename would not.
  if (::linkat(folder, temporary.c_str(), folder, name.c_str(), 0) != 0) {
    return errno;
  }
  // The file is made once it is linked; a temporary that can't be removed
  // stays beside the file.
  static_cast<void>(::unlinkat(folder, temporary.c_str(), 0));
  return 0;
}

// Makes a file `temporary` of `mode` in the folder, which no other has.
// Gives its descriptor or the errno of the last try.
std::expected<int, int> MakeTemporary(int folder, const std::string &name,
                                      mode_t mode, std::string &temporary,
                                      const FileCalls &calls) {
  int error = EEXIST;
  for (int attempt = 0; attempt < kNameTries && error == EEXIST; ++attempt) {
    temporary = TemporaryName(name, calls);
    if (temporary.empty()) {
      return std::unexpected(EIO);
    }
    const int file = calls.create(
        folder, temporary.c_str(),
        O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, kNewMode);
    if (file >= 0) {
      // The mode is set whole, whatever the umask took.
      if (::fchmod(file, mode) == 0) {
        return file;
      }
      error = errno;
      ::close(file);
      ::unlinkat(folder, temporary.c_str(), 0);
      return std::unexpected(error);
    }
    error = errno;
  }
  return std::unexpected(error);
}

}  // namespace

std::expected<FileId, int> SysDocumentFiles::Save(const std::string &path,
                                                  const TextChunks &chunks,
                                                  bool replace) {
  const Target target = Split(path);
  const kit::UniqueFd folder(OpenFolder(target.folder));
  if (folder.Get() < 0) {
    return std::unexpected(errno);
  }
  std::string temporary;
  const auto made = MakeTemporary(folder.Get(), target.name,
                                  ModeFor(folder.Get(), target.name, replace),
                                  temporary, calls_);
  if (!made) {
    return std::unexpected(made.error());
  }
  const kit::UniqueFd file(*made);
  struct stat info {};
  int error = WriteChunks(file.Get(), chunks, calls_);
  if (error == 0 && calls_.fsync(file.Get()) != 0) {
    error = errno;
  }
  if (error == 0 && calls_.fstat(file.Get(), &info) != 0) {
    error = errno;
  }
  if (error == 0) {
    error = Commit(folder.Get(), temporary, target.name, replace);
  }
  if (error != 0) {
    // The old file is as it was; only the temporary goes.
    ::unlinkat(folder.Get(), temporary.c_str(), 0);
    return std::unexpected(error);
  }
  // A failure to flush the folder doesn't undo a save that took.
  static_cast<void>(calls_.fsync(folder.Get()));
  return FileId{static_cast<std::uint64_t>(info.st_dev),
                static_cast<std::uint64_t>(info.st_ino)};
}

bool SysDocumentFiles::Exists(const std::string &folder,
                              const std::string &name) {
  const Target target = Split(folder + '/' + name);
  const kit::UniqueFd parent(OpenFolder(target.folder));
  struct stat info {};
  return parent.Get() >= 0 && ::fstatat(parent.Get(), target.name.c_str(),
                                        &info, AT_SYMLINK_NOFOLLOW) == 0;
}

}  // namespace solibre::toolkit::detail
// jscpd:ignore-end
