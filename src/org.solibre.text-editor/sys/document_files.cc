#include "document_files.h"

#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "core/editor_ports.h"

namespace solibre::texteditor {

namespace {

// A descriptor, closed when it goes.
class Descriptor {
 public:
  explicit Descriptor(int fd) : fd_(fd) {}
  Descriptor(const Descriptor &) = delete;
  Descriptor &operator=(const Descriptor &) = delete;
  Descriptor(Descriptor &&) = delete;
  Descriptor &operator=(Descriptor &&) = delete;
  ~Descriptor() {
    if (fd_ >= 0) {
      ::close(fd_);
    }
  }

  [[nodiscard]] int Get() const { return fd_; }

 private:
  int fd_;
};

std::unexpected<ReadFailure> Failed(ReadFailure::Kind kind, int error = 0) {
  return std::unexpected(ReadFailure{kind, error});
}

// Whether `error` from `open` means the last segment is a symlink, which
// `O_NOFOLLOW` refuses.
bool IsSymlinkRefusal(int error) { return error == ELOOP; }

// A block of `capacity` bytes, or none.
std::unique_ptr<char, FreeBytes> Allocated(std::size_t capacity) {
  // The file's bytes are one block that grows by `realloc` (R22).
  // NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
  return std::unique_ptr<char, FreeBytes>(
      static_cast<char *>(std::malloc(capacity)));
  // NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
}

// Grows `block` to `capacity` bytes, keeping what it holds; whether it could.
// A block that could not grow stays as it was.
bool Grown(std::unique_ptr<char, FreeBytes> &block, std::size_t capacity) {
  // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
  char *const grown = static_cast<char *>(std::realloc(block.get(), capacity));
  if (grown == nullptr) {
    return false;
  }
  // `realloc` freed or moved the old block: the new one is the owner's now.
  [[maybe_unused]] char *const old = block.release();
  block.reset(grown);
  return true;
}

// Reads `descriptor` to its end into `block`, which holds `capacity` bytes and
// grows by `realloc` when the file is longer than it said. Gives the bytes
// read, or why it could not.
std::expected<FileBytes, ReadFailure> ReadAll(int descriptor,
                                              std::size_t capacity) {
  std::unique_ptr<char, FreeBytes> block = Allocated(capacity);
  if (!block) {
    return Failed(ReadFailure::Kind::kNoMemory);
  }
  std::size_t size = 0;
  for (;;) {
    if (size == capacity) {
      if (capacity > std::numeric_limits<std::ptrdiff_t>::max() / 2) {
        return Failed(ReadFailure::Kind::kNoMemory);
      }
      capacity *= 2;
      if (!Grown(block, capacity)) {
        return Failed(ReadFailure::Kind::kNoMemory);
      }
    }
    const std::span<char> room =
        std::span<char>(block.get(), capacity).subspan(size);
    const ssize_t got = ::read(descriptor, room.data(), room.size());
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0) {
      return Failed(ReadFailure::Kind::kError, errno);
    }
    if (got == 0) {
      break;
    }
    size += static_cast<std::size_t>(got);
  }
  FileBytes bytes;
  bytes.data = std::move(block);
  bytes.size = size;
  return bytes;
}

}  // namespace

std::expected<FileBytes, ReadFailure> SysDocumentFiles::Read(
    const std::string &path) {
  constexpr int kFlags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC;
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const Descriptor file(::open(path.c_str(), kFlags));
  if (file.Get() < 0) {
    const int error = errno;
    return IsSymlinkRefusal(error) ? Failed(ReadFailure::Kind::kNotAFile)
                                   : Failed(ReadFailure::Kind::kError, error);
  }
  struct stat info {};
  if (::fstat(file.Get(), &info) != 0) {
    return Failed(ReadFailure::Kind::kError, errno);
  }
  if (!S_ISREG(info.st_mode)) {
    return Failed(ReadFailure::Kind::kNotAFile);
  }
  // The size is checked before anything is allocated for it.
  const auto size = static_cast<std::uint64_t>(info.st_size);
  if (size > most_bytes_) {
    return Failed(ReadFailure::Kind::kNoMemory);
  }
  // One byte more than the file says, so that the read that finds its end
  // needs no growth.
  auto read = ReadAll(file.Get(), static_cast<std::size_t>(size) + 1);
  if (read) {
    read->file = FileId{static_cast<std::uint64_t>(info.st_dev),
                        static_cast<std::uint64_t>(info.st_ino)};
  }
  return read;
}

namespace {

// The characters a temporary file's name takes after the target's name.
constexpr std::string_view kNameCharacters =
    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr std::size_t kNameSuffix = 6;
// How often a name that is taken is drawn again.
constexpr int kNameTries = 16;
constexpr mode_t kNewMode = 0600;
constexpr mode_t kModeBits = 07777;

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
std::string TemporaryName(const std::string &name) {
  std::array<unsigned char, kNameSuffix> entropy{};
  if (::getrandom(entropy.data(), entropy.size(), 0) !=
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
int WriteChunks(int file, const TextChunks &chunks) {
  int error = 0;
  chunks([file, &error](std::string_view chunk) {
    while (error == 0 && !chunk.empty()) {
      const ssize_t put = ::write(file, chunk.data(), chunk.size());
      if (put < 0 && errno == EINTR) {
        continue;
      }
      if (put < 0) {
        error = errno;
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
  return ::unlinkat(folder, temporary.c_str(), 0) == 0 ? 0 : errno;
}

// Makes a file `temporary` of `mode` in the folder, which no other has.
// Gives its descriptor or the errno of the last try.
std::expected<int, int> MakeTemporary(int folder, const std::string &name,
                                      mode_t mode, std::string &temporary) {
  int error = EEXIST;
  for (int attempt = 0; attempt < kNameTries && error == EEXIST; ++attempt) {
    temporary = TemporaryName(name);
    if (temporary.empty()) {
      return std::unexpected(EIO);
    }
    // openat is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const int file = ::openat(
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
  const Descriptor folder(OpenFolder(target.folder));
  if (folder.Get() < 0) {
    return std::unexpected(errno);
  }
  std::string temporary;
  const auto made =
      MakeTemporary(folder.Get(), target.name,
                    ModeFor(folder.Get(), target.name, replace), temporary);
  if (!made) {
    return std::unexpected(made.error());
  }
  const Descriptor file(*made);
  struct stat info {};
  int error = WriteChunks(file.Get(), chunks);
  if (error == 0 && ::fsync(file.Get()) != 0) {
    error = errno;
  }
  if (error == 0 && ::fstat(file.Get(), &info) != 0) {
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
  static_cast<void>(::fsync(folder.Get()));
  return FileId{static_cast<std::uint64_t>(info.st_dev),
                static_cast<std::uint64_t>(info.st_ino)};
}

bool SysDocumentFiles::Exists(const std::string &folder,
                              const std::string &name) {
  const Target target = Split(folder + '/' + name);
  const Descriptor parent(OpenFolder(target.folder));
  struct stat info {};
  return parent.Get() >= 0 && ::fstatat(parent.Get(), target.name.c_str(),
                                        &info, AT_SYMLINK_NOFOLLOW) == 0;
}

}  // namespace solibre::texteditor
